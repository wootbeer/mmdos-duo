# Releasing

A release is made by pushing a version tag. GitHub Actions then builds Windows, Linux (which also
runs on the Steam Deck) and Android, and publishes them on the Releases page:

- `mmdos-duo-<version>-windows-x64.zip`
- `mmdos-duo-<version>-linux-x64.tar.gz`
- `mmdos-duo-<version>-android.apk`

Each desktop download has the program, `START-HERE.txt`, empty `gamefiles/mm1` and `gamefiles/mm3`
folders, the README, the changelog and the licenses. The game files are never included. The
release notes are the version's section of `CHANGELOG.md`.

## The version
`VERSION` holds it. The APK's `versionName` is it, and its `versionCode` is made from it (1.2.3 is
10203). Android and Obtainium take a higher `versionCode` as an update, so every release needs a
higher version.

To release:
1. Put the new version in `VERSION` (for example `0.2.0`), add its section to `CHANGELOG.md`, and
   commit both on `main`.
2. Tag that commit and push the tag:
   ```
   git checkout main
   git pull
   git tag v0.2.0
   git push origin v0.2.0
   ```

The release job checks that the tag matches `VERSION`, and stops if it doesn't.

## The Android signing key
Android only installs an update signed with the same key as the app already installed. Releases
are signed with one key, kept in the repository's secrets. Other builds use the debug key.

Keep a copy of `mmdos-duo-release.jks` and its password somewhere safe, and never commit it
(`.gitignore` blocks `*.jks`). If it's lost, no later release can update an installed app: everyone
would have to uninstall (losing their settings and save states) and install again.

The secrets: on GitHub, the repository's Settings > Secrets and variables > Actions > New
repository secret, four times:

| Secret | Value |
|---|---|
| `MMDOS_KEYSTORE_BASE64` | the keystore file in base64 (below) |
| `MMDOS_KEYSTORE_PASSWORD` | the password |
| `MMDOS_KEY_ALIAS` | `mmdosduo` |
| `MMDOS_KEY_PASSWORD` | the password again |

The file in base64, on Windows (it goes to the clipboard):
```
[Convert]::ToBase64String([IO.File]::ReadAllBytes("mmdos-duo-release.jks")) | Set-Clipboard
```
On Linux: `base64 -w0 mmdos-duo-release.jks`.

A version tag whose build can't find `MMDOS_KEYSTORE_BASE64` fails rather than publish an APK
signed with the debug key.

To make a new key (only if starting over: it can't update installs signed with the old one):
```
keytool -genkeypair -keystore mmdos-duo-release.jks -alias mmdosduo -keyalg RSA -keysize 4096 -validity 10000 -dname "CN=wootbeer"
```

To sign a build on your own machine, set `MMDOS_KEYSTORE` to the keystore's path and the three
other variables above, then `gradle assembleRelease` in `android/`.

## Obtainium
In Obtainium, add the app with `https://github.com/wootbeer/mmdos-duo`. It finds the APK in each
release and offers each new one as an update.
