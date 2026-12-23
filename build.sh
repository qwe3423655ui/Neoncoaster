#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_SDK_ROOT:-$ROOT/sdk}"
NDKV="27.2.12479018"
API=24
PLATFORM=34
BUILD_TOOLS=34.0.0

mkdir -p "$SDK/cmdline-tools"
if [ ! -x "$SDK/cmdline-tools/latest/bin/sdkmanager" ]; then
  mkdir -p "$SDK/cmdline-tools/latest"
  curl -fsSL https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip -o /tmp/android-cmdline-tools.zip
  unzip -q -o /tmp/android-cmdline-tools.zip -d /tmp/android-cmdline-tools
  rm -rf "$SDK/cmdline-tools/latest"
  mkdir -p "$SDK/cmdline-tools/latest"
  mv /tmp/android-cmdline-tools/cmdline-tools/* "$SDK/cmdline-tools/latest/"
fi
export PATH="$SDK/cmdline-tools/latest/bin:$SDK/platform-tools:$PATH"
yes | sdkmanager --sdk_root="$SDK" --licenses >/dev/null 2>&1 || true
sdkmanager --sdk_root="$SDK" "platform-tools" "platforms;android-${PLATFORM}" "build-tools;${BUILD_TOOLS}" "ndk;${NDKV}"

if [ ! -d "$ROOT/raylib-5.5" ]; then
  curl -fsSL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz | tar -xz -C "$ROOT"
fi
R="$ROOT/raylib-5.5/src"
NDK="$SDK/ndk/$NDKV"
HOST="linux-x86_64"
TC="$NDK/toolchains/llvm/prebuilt/$HOST/bin"
GLUE="$NDK/sources/android/native_app_glue"

# raylib Android glue expects the platform's default EGL depth buffer.
# Patch only the value that breaks some modern Android GPU configurations.
sed -i 's/EGL_DEPTH_SIZE, 16/EGL_DEPTH_SIZE, 24/' "$R/platforms/rcore_android.c"

rm -rf "$ROOT/out"
mkdir -p "$ROOT/out/obj" "$ROOT/out/lib/arm64-v8a"
FLAGS=(--target="aarch64-linux-android${API}" -O2 -fPIC -DPLATFORM_ANDROID -DGRAPHICS_API_OPENGL_ES2 -I"$R" -I"$GLUE")
for src in "$R/rcore.c" "$R/rshapes.c" "$R/rtextures.c" "$R/rtext.c" "$R/rmodels.c" "$R/utils.c" "$GLUE/android_native_app_glue.c"; do
  "$TC/clang" "${FLAGS[@]}" -c "$src" -o "$ROOT/out/obj/$(basename "${src%.c}").o"
done
"$TC/clang++" "${FLAGS[@]}" -std=c++17 -DASSETS='""' "$ROOT/src/main.cpp" "$ROOT"/out/obj/*.o -shared -static-libstdc++ \
  -u ANativeActivity_onCreate -Wl,-z,max-page-size=16384 -llog -landroid -lEGL -lGLESv2 -lOpenSLES -lm -ldl \
  -o "$ROOT/out/lib/arm64-v8a/libmain.so"

BT="$SDK/build-tools/$BUILD_TOOLS"
"$BT/aapt" package -f -M "$ROOT/AndroidManifest.xml" -A "$ROOT/assets" -I "$SDK/platforms/android-$PLATFORM/android.jar" -F "$ROOT/out/unsigned.apk"
(cd "$ROOT/out" && zip -q -r unsigned.apk lib)
"$BT/zipalign" -f 4 "$ROOT/out/unsigned.apk" "$ROOT/out/aligned.apk"
KEYSTORE="$ROOT/out/neoncoast-debug.jks"
if [ ! -f "$KEYSTORE" ]; then
  keytool -genkeypair -keystore "$KEYSTORE" -storepass android -keypass android -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
fi
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android --out "$ROOT/out/NeonCoast.apk" "$ROOT/out/aligned.apk"
"$BT/apksigner" verify --verbose "$ROOT/out/NeonCoast.apk"
echo "Built: $ROOT/out/NeonCoast.apk"
