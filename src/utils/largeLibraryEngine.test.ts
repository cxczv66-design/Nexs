import test from 'node:test';
import assert from 'node:assert/strict';
import {
  INITIAL_SAMPLE_GAMES,
  MAX_TOTAL_GAMES,
  estimatePs3MemoryBudget,
  generateMassiveLibraryPack,
  mergeBuiltinExpansionPack,
  parseAndMergeLibraryJson,
  queryPagedLibrary,
} from './largeLibraryEngine.ts';

test('generateMassiveLibraryPack generates deterministic 5,000 multi-drive titles cleanly', () => {
  const packA = generateMassiveLibraryPack(5000);
  const packB = generateMassiveLibraryPack(5000);

  assert.equal(packA.length, 5000);
  assert.deepEqual(packA[0], packB[0]);
  assert.deepEqual(packA[4999], packB[4999]);

  const ids = new Set(packA.map((g) => g.titleId));
  assert.equal(ids.size, 5000);

  const hasHdd = packA.some((g) => g.locationLabel.startsWith('HDD0'));
  const hasUsb = packA.some((g) => g.locationLabel.startsWith('USB'));
  assert.equal(hasHdd, true);
  assert.equal(hasUsb, true);
});

test('generateMassiveLibraryPack respects MAX_TOTAL_GAMES (16,384) cap', () => {
  const capped = generateMassiveLibraryPack(25000);
  assert.equal(capped.length, MAX_TOTAL_GAMES);
});

test('parseAndMergeLibraryJson deduplicates overlapping Title IDs in O(N) while preserving user prefs', () => {
  const json = JSON.stringify({
    catalogName: 'Community Feed',
    items: [
      {
        titleId: 'blus30001',
        title: 'Midnight Horizon',
        region: 'USA',
        favorite: false,
        lastPlayedEpoch: 1700009999,
      },
      {
        titleId: 'NPEB90001',
        title: 'Voxel Forge Engine',
        region: 'EUR',
        sizeGb: 1.8,
        genreTag: 'HOMEBREW ENGINE',
      },
      {
        id: 'HBJP00420',
        title: 'Sakura Synth Tool',
      },
    ],
  });

  const res = parseAndMergeLibraryJson(INITIAL_SAMPLE_GAMES, json, 'External Manifest');
  assert.equal(res.error, undefined);
  assert.equal(res.summary.addedCount, 2);
  assert.equal(res.summary.mergedCount, 1);
  assert.equal(res.summary.totalAfter, INITIAL_SAMPLE_GAMES.length + 2);

  const existing = res.games.find((g) => g.titleId === 'BLUS30001');
  assert.ok(existing);
  assert.equal(existing.favorite, true);
  assert.equal(existing.lastPlayedEpoch, 1700009999);

  const inferredJpn = res.games.find((g) => g.titleId === 'HBJP00420');
  assert.ok(inferredJpn);
  assert.equal(inferredJpn.region, 'JPN');
});

test('parseAndMergeLibraryJson rejects empty, malformed, and invalid-shape JSON cleanly', () => {
  const emptyRes = parseAndMergeLibraryJson(INITIAL_SAMPLE_GAMES, '   ', 'Bad');
  assert.ok(emptyRes.error);
  assert.equal(emptyRes.games.length, INITIAL_SAMPLE_GAMES.length);

  const malformedRes = parseAndMergeLibraryJson(INITIAL_SAMPLE_GAMES, '{not-json', 'Bad');
  assert.ok(malformedRes.error);
  assert.equal(malformedRes.games.length, INITIAL_SAMPLE_GAMES.length);

  const wrongShape = parseAndMergeLibraryJson(INITIAL_SAMPLE_GAMES, '{"hello":"world"}', 'Bad');
  assert.ok(wrongShape.error);
  assert.equal(wrongShape.games.length, INITIAL_SAMPLE_GAMES.length);
});

test('mergeBuiltinExpansionPack stacks multiple huge libraries without duplicating on re-merge', () => {
  let lib = [...INITIAL_SAMPLE_GAMES];
  const r1 = mergeBuiltinExpansionPack(lib, 'homebrew_vault');
  assert.equal(r1.error, undefined);
  assert.equal(r1.summary.addedCount, 450);
  lib = r1.games;

  const r2 = mergeBuiltinExpansionPack(lib, 'multi_usb_index');
  assert.equal(r2.error, undefined);
  assert.equal(r2.summary.addedCount, 1200);
  lib = r2.games;

  // Re-merging homebrew_vault must merge 450 duplicates with 0 new additions
  const rDup = mergeBuiltinExpansionPack(lib, 'homebrew_vault');
  assert.equal(rDup.summary.addedCount, 0);
  assert.equal(rDup.summary.mergedCount, 450);
  assert.equal(rDup.games.length, lib.length);
});

test('queryPagedLibrary filters by sourceScope, searches, sorts, and clamps page bounds', () => {
  const base = generateMassiveLibraryPack(1500);
  const merged = mergeBuiltinExpansionPack(base, 'open_source_classics');
  assert.equal(merged.games.length, 1850);

  const mergedOnly = queryPagedLibrary(merged.games, {
    filterMode: 'All',
    regionFilter: 'All',
    sourceScope: 'merged',
    sortMode: 'A-Z',
    searchQuery: '',
    page: 999,
    pageSize: 24,
  });

  assert.equal(mergedOnly.totalFiltered, 350);
  assert.equal(mergedOnly.totalPages, 15);
  assert.equal(mergedOnly.safePage, 15);
  assert.equal(mergedOnly.items.length, 14);
  assert.equal(mergedOnly.mergedCount, 350);

  const usbOnly = queryPagedLibrary(merged.games, {
    filterMode: 'All',
    regionFilter: 'USA',
    sourceScope: 'usb',
    sortMode: 'Size',
    searchQuery: '',
    page: 1,
    pageSize: 24,
  });
  assert.ok(usbOnly.items.length === 24);
  assert.ok(usbOnly.items[0].sizeBytes >= usbOnly.items[1].sizeBytes);
  assert.ok(usbOnly.items.every((g) => g.locationLabel.startsWith('USB') && g.region === 'USA'));
});

test('estimatePs3MemoryBudget confirms 16,384 titles fit safely inside 256 MB XDR RAM budget', () => {
  const budget = estimatePs3MemoryBudget(16384);
  assert.equal(budget.textureCacheMb, 24);
  assert.equal(budget.withinBudget, true);
  assert.ok(budget.estimatedMetadataMb < 30);
});
