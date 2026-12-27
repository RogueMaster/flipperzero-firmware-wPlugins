#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris
#
# Says what the pipeline of main has to do with the commit that started it:
#
#   superseded  main moved on: the run of the newer push does the work
#   unsigned    commits since the last release have no signature, as after "Rebase and merge":
#               they must be signed first
#   ready       nothing else is needed before the tests and the release
#
# The release commits, which start no pipeline, do not supersede a commit.
#
# With --sign, the unsigned commits are signed with the key that git is set to use, and main is
# moved with a lease. That push starts the pipeline again.
#
# Usage: scripts/main-state.sh <commit> [--sign]
#   GH_TOKEN           for gh, may push to main with --sign
#   GITHUB_REPOSITORY  owner/name
# Prints the state. The commits it read go to scan.txt.
set -euo pipefail

commit=$1 sign=${2:-}

git fetch --quiet --tags origin +refs/heads/main:refs/remotes/origin/main
tip=$(git rev-parse origin/main)

superseded() {
  if ! git merge-base --is-ancestor "$commit" origin/main; then return 0; fi
  [ -n "$(git log --format=%H --invert-grep --extended-regexp --grep='^chore\(release\): ' "${commit}..origin/main")" ]
}

: > scan.txt
if superseded; then
  echo "main moved from ${commit:0:7} to ${tip:0:7}" >> scan.txt
  echo superseded
  exit 0
fi

base=$(git describe --tags --abbrev=0 --match 'v*' origin/main 2> /dev/null \
  || git rev-list --max-parents=0 origin/main)
gh api --paginate "repos/${GITHUB_REPOSITORY}/compare/${base}...${tip}?per_page=100" \
  --jq '.commits[] | [.sha, .commit.verification.reason] | @tsv' > verified.tsv
# In the order of the history, whatever the one of the API.
first=""
for sha in $(git rev-list --reverse "${base}..${tip}"); do
  reason=$(awk -v sha="$sha" '$1 == sha {print $2}' verified.tsv)
  if [ -z "$reason" ]; then
    echo "GitHub does not say whether ${sha} is signed" >&2
    exit 1
  fi
  echo "${sha:0:7} ${reason} $(git log -1 --format=%s "$sha")" >> scan.txt
  if [ "$reason" = "unsigned" ] && [ -z "$first" ]; then first=$sha; fi
done
rm verified.tsv

if [ -z "$first" ]; then
  echo ready
  exit 0
fi
if [ "$sign" != "--sign" ]; then
  echo unsigned
  exit 0
fi

# A new commit takes the place of each one: a tag would stay on the old one.
tags=$(git tag --contains "$first" --merged "$tip")
if [ -n "$tags" ]; then
  echo "a release holds commits that are not signed: ${tags//$'\n'/, }. Sign them and move the tags by hand" >&2
  exit 1
fi
git switch --quiet --detach "$tip"
# Every commit after the first unsigned one gets a new parent, so all are signed again.
git rebase --quiet --force-rebase --exec 'git commit --quiet --amend --no-edit -S' "${first}^" >&2
if git -c credential.helper= -c credential.helper='!gh auth git-credential' \
  push --quiet --force-with-lease="main:${tip}" origin HEAD:refs/heads/main; then
  echo unsigned
  exit 0
fi
# Something else was pushed meanwhile: its own run signs both.
git fetch --quiet --tags origin +refs/heads/main:refs/remotes/origin/main
if superseded; then
  echo "main moved on while the commits were signed" >> scan.txt
  echo superseded
  exit 0
fi
echo "main could not be moved" >&2
exit 1
