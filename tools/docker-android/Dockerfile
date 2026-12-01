# syntax=docker/dockerfile:1
FROM ubuntu:24.04

ENV ANDROID_HOME=/opt/android-sdk \
    ANDROID_NDK_VERSION=27.2.12479018 \
    ANDROID_API_LEVEL=36 \
    ANDROID_BUILD_TOOLS_VERSION=36.0.0 \
    QT_VERSION=6.10.1 \
    GRADLE_USER_HOME=/gradle-cache
ENV JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64

RUN --mount=type=secret,id=apt-ca,mode=0444,required=true \
    sed -i 's|http://|https://|g' /etc/apt/sources.list.d/ubuntu.sources \
    && echo 'Acquire::https::CAInfo "/run/secrets/apt-ca";' > /etc/apt/apt.conf.d/90bootstrap-ca \
    && apt-get -o Acquire::https::Timeout=35 update \
    && apt-get install -y --no-install-recommends \
        ca-certificates cmake curl g++ git libegl1 libgl1 libglib2.0-0t64 libxkbcommon0 \
        ninja-build openjdk-17-jdk-headless python3-venv unzip \
    && rm -rf /var/lib/apt/lists/* /etc/apt/apt.conf.d/90bootstrap-ca

RUN curl -fsSL https://dl.google.com/android/repository/commandlinetools-linux-12266719_latest.zip -o /tmp/sdk-tools.zip \
    && mkdir -p "$ANDROID_HOME/cmdline-tools" \
    && unzip -q /tmp/sdk-tools.zip -d "$ANDROID_HOME/cmdline-tools" \
    && rm /tmp/sdk-tools.zip \
    && yes | "$ANDROID_HOME/cmdline-tools/cmdline-tools/bin/sdkmanager" --sdk_root="$ANDROID_HOME" --licenses >/dev/null \
    && "$ANDROID_HOME/cmdline-tools/cmdline-tools/bin/sdkmanager" --sdk_root="$ANDROID_HOME" \
        "platform-tools" "platforms;android-${ANDROID_API_LEVEL}" \
        "build-tools;${ANDROID_BUILD_TOOLS_VERSION}" "ndk;${ANDROID_NDK_VERSION}"

RUN python3 -m venv /opt/aqt \
    && /opt/aqt/bin/pip install --no-cache-dir aqtinstall==3.3.0 \
    && /opt/aqt/bin/aqt install-qt linux desktop "$QT_VERSION" linux_gcc_64 --outputdir /opt/qt \
    && /opt/aqt/bin/aqt install-qt linux android "$QT_VERSION" android_arm64_v8a --outputdir /opt/qt \
        --modules qthttpserver qtwebsockets qtmultimedia \
    && rm -rf /opt/aqt

COPY build-apk.sh /usr/local/bin/build-apk
ENTRYPOINT ["bash", "/usr/local/bin/build-apk"]
