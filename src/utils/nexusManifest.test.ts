import test from 'node:test';
import assert from 'node:assert/strict';
import {
  buildLocalizationPairs,
  classifyFileCategory,
  filterRepoFiles,
  normalizeRepoFiles,
} from './nexusManifest';

test('normalizeRepoFiles strips NEXUS prefix and classifies categories', () => {
  const files = normalizeRepoFiles({
    '/NEXUS/source/main.cpp': 'int main() {\n  return 0;\n}\n',
    '/NEXUS/docs/ARCHITECTURE.md': '# Arch',
    '/NEXUS/localization/ar.json': '{}',
    '/NEXUS/Makefile': 'all:\n',
  });

  assert.equal(files.length, 4);
  assert.equal(files[0].path, 'docs/ARCHITECTURE.md');
  assert.equal(files[0].category, 'docs');
  assert.equal(files[1].path, 'localization/ar.json');
  assert.equal(files[1].category, 'localization');
  assert.equal(files[2].path, 'Makefile');
  assert.equal(files[2].category, 'build');
  assert.equal(files[3].path, 'source/main.cpp');
  assert.equal(files[3].lines, 4);
});

test('filterRepoFiles matches by category and search query', () => {
  const files = normalizeRepoFiles({
    '/NEXUS/source/localization/arabic_shaper.cpp': 'void shape() {}',
    '/NEXUS/source/core/nexus_error.cpp': 'void log() {}',
  });

  const matched = filterRepoFiles(files, 'arabic', 'source');
  assert.equal(matched.length, 1);
  assert.equal(matched[0].name, 'arabic_shaper.cpp');
  assert.equal(classifyFileCategory('tests/test_main.cpp'), 'tests');
  assert.equal(classifyFileCategory('scripts/build_release.sh'), 'build');
  assert.equal(classifyFileCategory('config/sfo.xml'), 'build');
  assert.equal(classifyFileCategory('release/SHA256SUMS.txt'), 'build');
  assert.equal(classifyFileCategory('release/BUILD_REPORT.md'), 'docs');
});

test('buildLocalizationPairs flattens nested EN and AR dictionaries', () => {
  const en = '{"app":{"title":"NEXUS"},"controls":{"cross":"Select"}}';
  const ar = '{"app":{"title":"NEXUS"},"controls":{"cross":"تأكيد"}}';
  const pairs = buildLocalizationPairs(en, ar);

  assert.equal(pairs.length, 2);
  assert.deepEqual(pairs[1], {
    key: 'controls.cross',
    en: 'Select',
    ar: 'تأكيد',
  });
});
