#!/usr/bin/env bash
# Publish the Gumroad custom profile page (profile.html) for @cuesampler.
# Usage: bash publish_profile.sh
set -euo pipefail
cd "$(dirname "$0")"

# 1) CLI installed?
if ! command -v gumroad >/dev/null 2>&1; then
  echo "== Installing Gumroad CLI =="
  if command -v brew >/dev/null 2>&1; then
    brew install antiwork/cli/gumroad
  else
    curl -fsSL https://gumroad.com/install-cli.sh | bash
  fi
fi

# 2) Authenticated? (probe with a harmless read; log in if it fails)
if ! gumroad user page url --json --no-input --non-interactive >/dev/null 2>&1; then
  echo "== Logging in =="
  gumroad auth login
fi

# 3) Preview: run the real sanitizer WITHOUT publishing
echo "== Preview / sanitization report =="
gumroad user page preview ./profile.html --json --no-input --non-interactive \
  | tee /tmp/gumroad_preview.json
echo
echo "Inspect .sanitization_report above. If it stripped anything, abort and"
echo "paste the report back to Claude to get profile.html fixed."
read -r -p "Report clean? Press Enter to PUBLISH (Ctrl-C to abort)... "

# 4) Publish
echo "== Publishing =="
gumroad user page publish ./profile.html --json --no-input --non-interactive

# 5) Verify live URL
echo "== Live URL =="
gumroad user page url --json --jq '.profile.landing_url' --no-input --non-interactive

# To roll back to the default Gumroad profile:
#   gumroad user page clear --yes --json --no-input --non-interactive
