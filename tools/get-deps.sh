#!/bin/sh
# Fetch the third-party sources Facet builds from that are not kept in the repo (same pins as CI).
set -e
cd "$(dirname "$0")/.."
[ -f third_party/opennurbs/opennurbs_public.h ] || {
  git clone --quiet https://github.com/mcneel/opennurbs.git third_party/opennurbs
  git -C third_party/opennurbs checkout --quiet eb92af3
}
echo "third_party ready (openNURBS eb92af3 for Rhino .3dm export)"
