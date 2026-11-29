import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const APP_DIR = fileURLToPath(new URL('../flipper-app', import.meta.url));

// ? Windows ships the py launcher, everywhere else the interpreter is python3
const PYTHON = process.platform === 'win32' ? 'py' : 'python3';

const { status, error } = spawnSync(
  PYTHON,
  ['-m', 'ufbt', ...process.argv.slice(2)],
  { cwd: APP_DIR, stdio: 'inherit' },
);

if (error) {
  console.error(`Could not run ${PYTHON}: ${error.message}`);
}

process.exit(status ?? 1);
