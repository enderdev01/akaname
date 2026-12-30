This is a Blood package (`package.blood` + `.blood` files).
Run `blood guide` for syntax/laws, `blood guide std` for typed stdlib signatures, and `blood guide list` for all topics.
Run `blood check` and `blood test` after edits (both auto-sync disk).
On macOS, `./check.sh` does both.

## Rules
- Never test cleaning or uninstalling against the real home folder or real apps.
- UI strings and code comments in Spanish, identifiers in English.
- No network requests, except the update check and download in `renew.blood`: GitHub releases of this repo only, nothing sent.

## Branches
Work only on `feat/`, `fix/` or `hotfix/` branches cut from an updated `main`. Never commit or push to `main`: only the owner decides each merge.

## Commits
Conventional commits. No AI attribution trailers (`Co-Authored-By`, "Generated with").
