#!/bin/sh
# make.sh - READ-ME-FIRST.pdf from read-me-first.html, with Chrome (or Chromium): it has to stay one page
cd "$(dirname "$0")"
for c in "$CHROME" google-chrome chromium "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
do command -v "$c" >/dev/null 2>&1 && break; done
"$c" --headless --no-sandbox --disable-gpu --allow-file-access-from-files --no-pdf-header-footer --print-to-pdf=READ-ME-FIRST.pdf "file://$PWD/read-me-first.html"
