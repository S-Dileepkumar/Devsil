# Workspace Rules

## Git Workflow: Always Commit and Push Verified Changes
- After making code changes and verifying them (build/tests passing), automatically stage only the files you modified for the task, commit with a concise descriptive message, and push to the current branch's remote.
- Do not stage unrelated pre-existing dirty or temporary files (e.g., `.swp` files, untracked scratch files) unless explicitly asked.
- If a push fails (e.g., auth, branch protection, or non-fast-forward conflict), report the error clearly instead of force-pushing.
