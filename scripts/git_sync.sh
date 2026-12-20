#!/usr/bin/env bash
# scripts/git_sync.sh — Single script for DevSil git cleanup, commit, and push.
# Usage: ./scripts/git_sync.sh ["commit message"]

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

COMMIT_MSG="${1:-Sync source, docs, and CI updates}"

# 1. Remove any tracked files that are now ignored by .gitignore (index only)
git ls-files -c -i --exclude-standard -z | xargs -0 -r git rm --cached -q

# 2. Stage all allowed source, test, and doc changes
git add -A

# 3. Show status summary
git status -s

# 4. Commit only if there are staged changes
if git diff --cached --quiet; then
    echo "Nothing new to commit."
else
    git commit -m "$COMMIT_MSG"
fi

# 5. Push to origin/main
git push origin main
