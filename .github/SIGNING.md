# APK signing secret for CI

The build workflow can sign release APKs on pushes to `main` and manual runs.
Pull requests do not receive the secret and produce only an unsigned APK.

## Secret

Set exactly one repository secret:

- **Name:** `WACK_RELEASE_KEYSTORE_BASE64`
- **Value:** the base64-encoded contents of a **PKCS12** keystore (`.p12`)
  containing an Android signing **private key and its certificate**.
- The keystore and private-key passwords must both be **empty**. CI invokes
  `apksigner` with `--ks-pass pass:` and `--key-pass pass:`.
- Use one continuous base64 string, not a public-key fingerprint, certificate
  alone, SSH key, password, or base64-encoded text file.

## Forks

Do **not** ask for or reuse the original WACK signing key. Create your own
Android signing key for your fork and store that key in the secret. A fork's
builds cannot use the upstream signing identity, and APK updates require the
same signer as the previously installed APK unless the app is uninstalled.

The key is still a private signing credential even with an empty password.
Anyone who obtains it can sign APKs under your signing identity. Keep the
PKCS12 file out of Git and do not paste its contents into issues, pull
requests, logs, or this document. GitHub Actions secrets are masked in logs,
but anyone with permission to edit the workflow can potentially use them.

## Local verification

After signing, verify the APK with your installed Android build tools:

```sh
$ANDROID_HOME/build-tools/VERSION/apksigner verify --verbose wack-release.apk
```

The unsigned artifact is `app-release-unsigned.apk`; the signed artifact is
`wack-release.apk`.
