# Neon Coast — Android

Native C++ / raylib 5.5 Android NativeActivity game. The game source and supplied 3D assets are kept intact.

## Build locally

```bash
./build.sh
```

Requirements: Linux, curl, unzip, zip, Java 17, Android SDK command-line tools. The script installs Android platform 34, build-tools 34.0.0 and NDK 27.2.12479018, downloads raylib 5.5, compiles arm64-v8a and signs `out/NeonCoast.apk` with a debug key.

## GitHub Actions

The workflow at `.github/workflows/android.yml` builds on push to `main`/`master` or manually via **Actions → Android APK → Run workflow**. Download `NeonCoast-APK` from the run's Artifacts section.

The APK is signed with a debug key for testing; use a private release keystore for publishing.
