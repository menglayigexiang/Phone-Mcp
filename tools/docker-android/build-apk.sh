set -euo pipefail
shopt -s nullglob

ref=${1:-main}
if [[ ! "$ref" =~ ^[a-fA-F0-9]{40}$ ]]; then
    git check-ref-format --branch "$ref" >/dev/null
    ref="refs/heads/$ref"
fi

workspace=$(mktemp -d)
git -C "$workspace" init --quiet
git -C "$workspace" fetch --no-tags --depth=1 https://github.com/menglayigexiang/Phone-Mcp.git "$ref"
git -C "$workspace" checkout --quiet --detach FETCH_HEAD
sha=$(git -C "$workspace" rev-parse HEAD)
printf 'Building commit %s\n' "$sha"

"/opt/qt/$QT_VERSION/android_arm64_v8a/bin/qt-cmake" \
    -S "$workspace/src" -B "$workspace/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DQT_HOST_PATH="/opt/qt/$QT_VERSION/gcc_64" \
    -DANDROID_SDK_ROOT="$ANDROID_HOME" \
    -DANDROID_NDK_ROOT="$ANDROID_HOME/ndk/$ANDROID_NDK_VERSION" \
    -DQT_ANDROID_TARGET_SDK_VERSION="$ANDROID_API_LEVEL"
cmake --build "$workspace/build" --target apk

apks=("$workspace"/build/android-build*/build/outputs/apk/debug/*.apk)
if (( ${#apks[@]} != 1 )); then
    printf 'Expected one debug APK, found %s\n' "${#apks[@]}" >&2
    exit 1
fi
"$ANDROID_HOME/build-tools/$ANDROID_BUILD_TOOLS_VERSION/zipalign" -c -P 16 4 "${apks[0]}"

output="/output/PhoneMcp.apk"
pending=$(mktemp /output/.PhoneMcp.XXXXXXXX)
trap 'rm -f -- "$pending"' EXIT
cp -- "${apks[0]}" "$pending"
mv -fT -- "$pending" "$output"
printf 'APK output: %s\n' "$output"
