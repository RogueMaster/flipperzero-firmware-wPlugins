# Public source boundary

- Import only reviewed source files; never merge private repository history.
- Keep credentials, captures, operational logs, research, SDK caches and generated
  binaries out of this repository. Ignore rules do not replace a staged-file review.
- Use GitHub-hosted CI runners only; no personal or self-hosted machines.
- Public preparation does not authorize pushing, creating remote repositories,
  changing visibility, creating release tags or publishing releases.

# Linux development environment

- On Windows, prefer WSL Containers (`wslc.exe`) for local Linux builds, tests, and isolated Linux tooling. Use this in place of a long-lived WSL distribution or Docker Desktop for these tasks.
- Use native Windows tooling for Windows builds and tests. Keep hardware-dependent validation on a supported target host when the required GPU or runtime is unavailable in local containers.
- If `wslc` is unavailable, fall back to an existing WSL distribution and mention the fallback. Also allow a fallback when explicitly requested or when a concrete `wslc` limitation prevents the task; explain the limitation.
- This preference covers local development and testing. It does not authorize publishing container images or changing deployment or release workflows.
