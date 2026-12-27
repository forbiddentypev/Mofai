# Fedora RPM repository

Packages `mofai-editor` and `mofai-devel` for Fedora 43, 44 and 45 (x86_64).
`.github/workflows/rpm.yml` builds and tests them; pushing a `v*` tag also signs
and publishes them to GitHub Pages.

## One-time setup

1. In the GitHub repository, open Settings > Pages and set the source to
   **GitHub Actions**.
2. On your own computer, create a signing key and store it as a secret:

   ```sh
   export GNUPGHOME=$(mktemp -d)
   gpg --batch --passphrase '' --quick-gen-key 'Mofai RPM signing' rsa4096 sign never
   gpg --armor --export-secret-keys 'Mofai RPM signing' |
       gh secret set RPM_GPG_PRIVATE_KEY -R forbiddentypev/Mofai
   ```

   Keep a private backup of the key, then delete the temporary directory.
3. If the `github-pages` environment restricts deployment branches, also allow
   tags matching `v*` (Settings > Environments > github-pages).

## Publish

Merge to `main`, then tag the release (the version comes from `CMakeLists.txt`):

```sh
git tag v0.1.3 && git push origin v0.1.3
```

Each publish replaces the site with the newest packages only.

## Install

```sh
sudo curl -o /etc/yum.repos.d/mofai.repo https://forbiddentypev.github.io/Mofai/mofai.repo
sudo dnf install mofai-editor mofai-devel
```
