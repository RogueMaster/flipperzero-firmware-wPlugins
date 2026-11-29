import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';

const ROOT = fileURLToPath(new URL('..', import.meta.url));
const APP_CHANGELOG = 'flipper-app/docs/CHANGELOG.md';
const RELEASED_TYPES = /^(feat|fix|perf)(\([^)]*\))?!?: (.+)$/;

const version = process.argv[2] ?? '';

if (!/^\d+\.\d+\.\d+$/.test(version)) {
  console.error('Usage: node scripts/version.mjs <major.minor.patch>');
  process.exit(1);
}

// * the Flipper catalog only takes major.minor, so a patch release keeps the app version it had
const appVersion = version.split('.').slice(0, 2).join('.');

function read(path) {
  return readFileSync(ROOT + path, 'utf8');
}

function replaceIn(path, pattern, replacement) {
  const content = read(path);

  if (!pattern.test(content)) {
    throw new Error(`No version found in ${path}`);
  }

  writeFileSync(ROOT + path, content.replace(pattern, replacement));
}

function git(...args) {
  return execFileSync('git', args, {
    cwd: ROOT,
    stdio: ['ignore', 'pipe', 'ignore'],
  })
    .toString()
    .trim();
}

function changesSinceLastTag() {
  let range = 'HEAD';

  try {
    range = `${git('describe', '--tags', '--abbrev=0', '--match', 'v*')}..HEAD`;
  } catch {
    // ? there is no tag before the first release, so everything counts
  }

  return git('log', range, '--format=%s')
    .split('\n')
    .map((subject) => subject.match(RELEASED_TYPES))
    .filter(Boolean)
    .map((match) => `- ${match[3]}`);
}

function updateAppChangelog() {
  const heading = `v${appVersion}:`;
  const changes = changesSinceLastTag();
  const current = read(APP_CHANGELOG).trim();
  // ? the catalog wants every version as "v1.0:" followed by its changes, newest first
  const released = current.startsWith('v') ? current : '';

  if (changes.length === 0) {
    return;
  }

  const updated = released.startsWith(heading)
    ? released.replace(heading, [heading, ...changes].join('\n'))
    : [heading, ...changes, '', released].join('\n');

  writeFileSync(ROOT + APP_CHANGELOG, `${updated.trim()}\n`);
}

replaceIn('library.properties', /^version=.*$/m, `version=${version}`);
replaceIn(
  'src/flipperlog/config.h',
  /^(#define FLIPPERLOG_VERSION\s+)".*"$/m,
  `$1"${version}"`,
);
replaceIn(
  'flipper-app/application.fam',
  /fap_version=".*"/,
  `fap_version="${appVersion}"`,
);
updateAppChangelog();

console.log(`Library ${version}, app ${appVersion}`);
