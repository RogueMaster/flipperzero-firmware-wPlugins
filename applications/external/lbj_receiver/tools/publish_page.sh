#!/bin/sh
# Publish the companion page with the timetable of this version: puts web/ on the
# branch gh-pages, which GitHub Pages serves.
#
#     tools/publish_page.sh output_gtfs.zip
set -e
gtfs=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
cd "$(dirname "$0")/.."
python3 -I tools/make_timetable.py "$gtfs" web/timetable.bin \
    --extra tools/extra_trains.csv --about web/timetable.json --at-least 10000

git fetch -q origin
parent=$(git rev-parse -q --verify refs/remotes/origin/gh-pages || true)
index=$(mktemp -d)
trap 'rm -rf "$index"' EXIT
export GIT_INDEX_FILE="$index/index"
git --work-tree=web add -f -A .
git update-index --add --cacheinfo "100644,$(git hash-object -w /dev/null),.nojekyll"
tree=$(git write-tree)
commit=$(git commit-tree "$tree" ${parent:+-p "$parent"} -m "Publish the page of $(git rev-parse --short HEAD)")
git push origin "$commit:refs/heads/gh-pages"
