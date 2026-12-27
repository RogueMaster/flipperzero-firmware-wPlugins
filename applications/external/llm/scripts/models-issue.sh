#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris
#
# Keeps one issue open while the update of the models needs attention: the same one is used
# until it is closed, not a new one every week.
#
# Usage: scripts/models-issue.sh open <file>      creates or updates it with a Markdown file,
#                                                 and prints its number
#        scripts/models-issue.sh close <comment>  closes it, if there is one
#   GH_TOKEN  the token of the workflow. Only an issue that it opened is changed, and its owner
#             is notified, which would not be the case with their own token.
set -euo pipefail

title="The update of the models needs attention"

action=$1 text=$2
number=$(gh issue list --state open --author app/github-actions --json number,title \
  | jq -r --arg title "$title" '[.[] | select(.title == $title) | .number][0] // empty')

case "$action" in
  open)
    if [ -n "$number" ]; then
      gh issue edit "$number" --body-file "$text" > /dev/null
    else
      url=$(gh issue create --title "$title" --body-file "$text")
      number=${url##*/}
    fi
    echo "$number"
    ;;
  close)
    if [ -n "$number" ]; then gh issue close "$number" --comment "$text"; fi
    ;;
  *)
    echo "unknown action: $action" >&2
    exit 2
    ;;
esac
