# crash_report_worker

The receiving end of the game's crash and hang reports (`src/diag/crash_report.h`). A Cloudflare
Worker: it takes the report a player chose to send and files it in a private GitHub repository.

## What it does

`POST /v1/report`, body = the report text (`src/diag/crash_report_rules.h` has its format).

| Step | Rule |
|---|---|
| Sender | the `User-Agent` must start with `OpenBA/`; anything else is refused (403) |
| Size | 256 KB at most (413) |
| Rate | 5 reports a minute per sender address (429); the address is the limiter's key and is not stored or logged |
| Header | `OpenBA-Report: 1`, then `Kind` (crash / hang), `Version` and `Platform` are required (400) |
| Fingerprint | SHA-256 of kind, version, commit, platform and the first 6 `<module> + 0x<offset>` frames; 16 hex digits |
| New fingerprint | one issue, labelled `fp:<fingerprint>`, the kind, `v<version>` and the platform; the report is its body (cut to 60 000 characters, head and tail kept) |
| Known fingerprint | a `Seen again: <date>, <version>, <platform>` comment on that issue, up to 100 comments; later reports of it are counted as received and dropped |

Nothing is kept by the Worker itself: no database, no log (`observability` is off in
`wrangler.toml`).

## Deploy

Wrangler needs Node 22.19 or newer.

```bash
cd tools/crash_report_worker
npx wrangler@latest login                      # once, opens a browser
npx wrangler@latest deploy
npx wrangler@latest secret put GITHUB_REPO     # the reports repository, "owner/name"
npx wrangler@latest secret put GITHUB_TOKEN    # paste the token; or: < token_file
```

Both are secrets, so neither the repository's name nor the token is in this tree. `GITHUB_TOKEN` is
a fine-grained personal access token limited to that one repository with the single permission
Issues: read and write.

The deploy prints the Worker's address (`openba-crash-report.<account>.workers.dev`). That host is
`kHost` in `src/diag/crash_report.cpp`; a changed address needs a new game build.

## Check it

```bash
curl -i -A "OpenBA/test" --data-binary @report.txt https://<host>/v1/report
```

`201 filed <n>` for a new crash, `200 counted <n>` for a known one.
