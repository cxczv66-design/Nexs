import test from 'node:test';
import assert from 'node:assert/strict';
import {
  INITIAL_STORE_ITEMS,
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
} from './storeCatalogEngine';

test('buildStoreExpansionPack creates 400 homebrew games, 250 apps/tools, and 1500 live wallpapers', () => {
  const games = buildStoreExpansionPack('homebrew_games_400');
  const tools = buildStoreExpansionPack('ps3_apps_tools_250');
  const walls = buildStoreExpansionPack('wallpapers_themes_1500');

  assert.equal(games.length, 400);
  assert.equal(tools.length, 250);
  assert.equal(walls.length, 1500);
  assert.ok(walls.every((w) => w.category === 'Wallpapers' && Boolean(w.wallpaperTheme)));

  let merged = mergeStoreCatalogItems(INITIAL_STORE_ITEMS, games).items;
  merged = mergeStoreCatalogItems(merged, tools).items;
  merged = mergeStoreCatalogItems(merged, walls).items;
  assert.equal(merged.length, INITIAL_STORE_ITEMS.length + 2150);

  // Deduplicates cleanly on re-merge
  const remerge = mergeStoreCatalogItems(merged, games);
  assert.equal(remerge.addedCount, 0);
  assert.equal(remerge.updatedCount, 400);

  const paged = queryStoreCatalogPaged(merged, 'Wallpapers', 'Quantum', 0, 24);
  assert.ok(paged.totalFiltered > 100);
  assert.equal(paged.items.length, 24);
});

test('mergeStoreCatalogJson parses external store feeds and rejects invalid JSON', () => {
  const bad = mergeStoreCatalogJson(INITIAL_STORE_ITEMS, '{bad');
  assert.ok(bad.error);

  const json = JSON.stringify({
    items: [
      {
        id: 'EXT_TOOL_01',
        title: 'External PKG Tool',
        category: 'Tools',
        sizeBytes: 12582912,
        packageUrl: 'https://repo.example.org/ext_tool.pkg',
        sha256: 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',
      },
    ],
  });
  const ok = mergeStoreCatalogJson(INITIAL_STORE_ITEMS, json, 'External Repo');
  assert.equal(ok.error, undefined);
  assert.equal(ok.addedCount, 1);
  const added = ok.items.find((i) => i.id === 'EXT_TOOL_01');
  assert.ok(added && added.category === 'Tools' && added.origin === 'REMOTE');
});

test('download manager ticks high-speed multi-lane jobs, pauses on disconnect, and auto-resumes via HTTP 206', () => {
  const downloadable = INITIAL_STORE_ITEMS.find((i) => i.id === 'NX_HB_NEON_VECTOR');
  const app = INITIAL_STORE_ITEMS.find((i) => i.id === 'NX_APP_FTP_TURBO');
  assert.ok(downloadable && app);

  let jobs = createSimDownloadJob([], downloadable, 1, true).jobs;
  jobs = createSimDownloadJob(jobs, app, 2, true).jobs;
  assert.equal(jobs.length, 2);

  // Advance online for 500ms -> both jobs download concurrently
  jobs = tickSimDownloads(jobs, true, 500, 3, 60 * 1024 * 1024);
  assert.ok(jobs.every((j) => j.downloadedBytes > 0 && j.state === 'Downloading'));
  const savedBytes = jobs[0].downloadedBytes;

  // Simulate network drop -> active jobs auto-pause & preserve partial bytes
  jobs = tickSimDownloads(jobs, false, 250);
  assert.ok(jobs.every((j) => j.state === 'Paused' && j.interruptedByDisconnect));
  assert.equal(jobs[0].downloadedBytes, savedBytes);

  // Reconnect -> jobs automatically resume from exact saved bytes (HTTP 206) and complete + verify SHA-256
  for (let step = 0; step < 30; step += 1) {
    jobs = tickSimDownloads(jobs, true, 500, 3, 60 * 1024 * 1024);
  }
  assert.ok(jobs.every((j) => j.state === 'Completed' && j.resumedFromPartial && j.sha256Verified));

  // Manual pause/resume/cancel/clear helpers
  const demoRejected = createSimDownloadJob(jobs, INITIAL_STORE_ITEMS[0], 3, true);
  assert.ok(demoRejected.reason);

  const wall = INITIAL_STORE_ITEMS.find((i) => i.id === 'NX_WALL_QUANTUM_AURORA');
  assert.ok(wall);
  let nextJobs = createSimDownloadJob(jobs, wall, 4, true).jobs;
  nextJobs = togglePauseSimDownload(nextJobs, 4, true);
  assert.equal(nextJobs.find((j) => j.jobId === 4)?.state, 'Paused');
  nextJobs = togglePauseSimDownload(nextJobs, 4, true);
  assert.equal(nextJobs.find((j) => j.jobId === 4)?.state, 'Queued');
  nextJobs = cancelSimDownload(nextJobs, 4);
  assert.equal(nextJobs.find((j) => j.jobId === 4)?.state, 'Cancelled');
  const cleared = clearFinishedSimDownloads(nextJobs);
  assert.equal(cleared.length, 0);

  assert.equal(formatTransferSpeed(52 * 1024 * 1024), '52.0 MB/s');
  assert.equal(formatEta(75), '1m 15s');
  assert.equal(summarizeSimDownloads(jobs).completedCount, 2);
});
