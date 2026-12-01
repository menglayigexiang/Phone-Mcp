[CmdletBinding()]
param(
    [ValidateNotNullOrEmpty()]
    [string]$Ref = 'main',
    [switch]$RebuildImage
)

$ErrorActionPreference = 'Stop'
$image = 'phone-mcp-android-builder:local'
$engine = docker info --format '{{.OSType}}'
if ($LASTEXITCODE -ne 0 -or $engine -ne 'linux') {
    throw 'Start Docker Desktop in Linux container mode.'
}

$existingImage = docker image ls --quiet $image
if ($LASTEXITCODE -ne 0) {
    throw 'Could not check the Docker image.'
}
if ($RebuildImage -or -not $existingImage) {
    $buildOptions = @()
    if ($RebuildImage) {
        $buildOptions = @('--pull', '--no-cache')
    }
    # The minimal Ubuntu image needs a CA bundle before it can use HTTPS APT.
    $caBundle = New-TemporaryFile
    try {
        Invoke-WebRequest -UseBasicParsing -Uri 'https://curl.se/ca/cacert.pem' -OutFile $caBundle.FullName
        docker build --platform linux/amd64 --tag $image @buildOptions `
            --secret "id=apt-ca,src=$($caBundle.FullName)" $PSScriptRoot
        if ($LASTEXITCODE -ne 0) {
            throw 'Docker image build failed.'
        }
    } finally {
        Remove-Item -LiteralPath $caBundle.FullName
    }
}

$output = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../build'))
$buildScript = Join-Path $PSScriptRoot 'build-apk.sh'
New-Item -ItemType Directory -Path $output -Force | Out-Null
docker run --rm --platform linux/amd64 `
    --mount "type=bind,source=$output,target=/output" `
    --mount "type=bind,source=$buildScript,target=/usr/local/bin/build-apk,readonly" `
    --mount 'type=volume,source=phone-mcp-gradle-cache,target=/gradle-cache' `
    $image $Ref
if ($LASTEXITCODE -ne 0) {
    throw 'Android APK build failed.'
}
Write-Host "APK output: $(Join-Path $output 'PhoneMcp.apk')"
