# Readable account storage

User request, 2026-11-14: save each player's username, e-mail address and actual
password in a readable plaintext file, one account per row.
Scope confirmed by the user: existing BarSteak web accounts only. Their
authentication stays in the original web client's bridge; gameplay uses the
original client protocol and the C++ `StarBreakServer`.

`game/scripts/web_accounts.gd` writes `accounts.jsonl` beside `accounts.json`
inside the server's `--accounts=<dir>` directory. Each physical line is a JSON
object with `username`, `email` and `password`. The password is the actual
password, not its hash. Quotes, tabs, backslashes and line breaks use JSON
escaping, so even those passwords occupy one physical row and decode exactly.
Rows are sorted by account key; signing in updates a row rather than adding
another copy. Guests have empty e-mail and password fields.

Registration (both the Godot and original web-client paths), successful password
login, e-mail adoption and password changes refresh the file. The original
PBKDF2 password and e-mail digest checks still authenticate accounts; tokens
are never used as recorded passwords. The readable values also persist in
`accounts.json` so restarting the server can rebuild `accounts.jsonl`.
The original client's change-password response also retains its supplied
e-mail address after success, including for an older hash-only account.

Existing password and e-mail hashes cannot be reversed. Old accounts initially
have empty readable fields; a successful password login records the entered
password, and an e-mail login records its address only when it matches the
existing digest (or adopts an address for an account that had none). A token
login cannot fill unknown values. Desktop players authenticated through the
original client do not provide an e-mail/password to this account store and
therefore have no such credentials to export.

Both files are replaced through temporary files. On Unix, the temporary files
are restricted to the server user before any credentials are written, and
retain those permissions after replacement. These files contain raw passwords;
anyone who can read them can see those passwords. They and their temporary files
are excluded from Git. This change does not deploy or export any live accounts.

Verification uses synthetic accounts in a temporary isolated directory:

```bash
/Applications/Godot.app/Contents/MacOS/Godot --headless --path game \
  --script res://tools/web_accounts_storage_verify.gd
```

It covers exact credential round trips (including Unicode and line breaks),
registration, wrong-password refusal, repeated login without duplicate rows,
password changes and token revocation, e-mail uniqueness/adoption, guest
conversion with character preservation, hash-only account migration, restart
and regeneration, and Unix file permissions. The test removes its files.

For the November 15 midnight deployment, the user also requested that players
sign in again. `research/tools/oracle/deploy.sh --force-web-relogin` stops the
account-writing services during activation, then runs `force_web_relogin.py`
to clear registered accounts' saved tokens before restarting those services.
Passwords, addresses, profile mappings and character saves are preserved.
Passwordless guests keep their tokens and browser identities. The flag is
opt-in, so later ordinary deployments do not repeatedly revoke logins.

## Private download and account recovery

The forced-login deployment also creates a private ZIP backup under
`/home/ubuntu/barsteak-recovery/` while the account services and game server
are stopped. It includes the complete web-account directory (including the
readable `accounts.jsonl`, password verification data, guest/browser mappings
and singleplayer saves), native player profiles, and `profile-links.json`.
Shared native profiles are included because web and desktop characters can
be linked. Every file has a SHA-256 checksum in `recovery-manifest.json`.
The archive has mode 0600 and is downloaded using the existing SSH identity;
it is not published as a web URL.

Download a fresh backup after deployment (creates a new ZIP; refuses to
overwrite an existing local file):

```bash
python3 research/tools/oracle/web_account_recovery.py download \
  builds/oracle/recovery/web-accounts-backup.zip
```

To download a specific deployment backup instead, append
`--remote-archive /home/ubuntu/barsteak-recovery/<archive>.zip`.
Fresh downloads copy the current atomically saved files; the deployment
backup is taken with services stopped for a consistent restore point.

Verify and restore into a new or empty data directory:

```bash
python3 research/tools/oracle/web_account_recovery.py verify \
  builds/oracle/recovery/web-accounts-backup.zip
python3 research/tools/oracle/web_account_recovery.py restore \
  builds/oracle/recovery/web-accounts-backup.zip /path/to/recovered-barsteak-data
```

Recovery validates checksums and paths before writing, refuses to overwrite
existing data, preserves credentials and account-to-character links, rebuilds
the readable row file, and revokes registered accounts' old remembered tokens.
Guests retain their browser identities. To activate recovered data, stop the
game server and bridge, preserve the existing data directory as a rollback,
install the restored directory at their configured data path with ownership
set to the service user, then restart the services. No password reset is
needed when restoring valid password hashes, even when older readable fields
were still unknown. Backups include only information the server already has;
they cannot reconstruct a password that was never recorded in plaintext.

Verified locally against Claude's snap22 release: 37 account/relogin/recovery
checks and 6 Python recovery tests passed, including real password login after
restoration, guest identity and character preservation, tamper/traversal refusal,
and protection against overwriting existing data. The web bridge passed
Godot's `--check-only` script validation. During verification, the unchanged
account code reproduced a shutdown crash after a hashing job: its worker-pool
tasks were never collected. `_finish` now waits for and releases each completed
job before delivering its result, giving the updated test a clean shutdown.
