# Build the Android maintenance APK without Gradle.
#
# V1.5.4.2: recovery build with SYS_DIAG (feature bit15) on top of the
# V1.5.4 MOTOR_DIAG/BUILD_INFO telemetry and M1a BLE/UI fixes. The verified
# V1.5.3 APK (code 10) and M1a APK (code 12) are kept untouched. The old
# V1.5.4 APK (code 13) is also not overwritten; this builds code 15 / 1.5.4.2.
#
# Uses only the Android SDK command line tools:
#   aapt2 link -> javac -> d8 -> zip merge -> zipalign -> apksigner
# This keeps the build reproducible on a machine without Android Studio.

param(
    [string]$Sdk = "C:\Android\sdk",
    [string]$Out = "chen_bot_v1.5.4.2.apk",
    [int]$VersionCode = 15,
    [string]$VersionName = "1.5.4.2"
)

$ErrorActionPreference = "Continue"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$build = Join-Path $root "build"
New-Item -ItemType Directory -Force -Path $build | Out-Null

# Start from clean class/dex intermediates so stale inner classes cannot leak
# into the new dex; the APKs in the parent directory are never touched.
foreach ($intermediate in @((Join-Path $build "classes"), (Join-Path $build "dex"))) {
    if (Test-Path $intermediate) { Remove-Item -Recurse -Force $intermediate }
}

function Find-Tool([string]$name, [string]$pattern) {
    $hit = Get-ChildItem -Path $Sdk -Recurse -Filter $name -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match $pattern } |
        Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $hit) { throw "找不到 $name（$pattern）" }
    return $hit.FullName
}

$btDir = Get-ChildItem -Path (Join-Path $Sdk "build-tools") -Directory -ErrorAction SilentlyContinue |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $btDir) { throw "缺少 build-tools" }
$aapt2 = Join-Path $btDir.FullName "aapt2.exe"
$d8 = Join-Path $btDir.FullName "d8.bat"
$zipalign = Join-Path $btDir.FullName "zipalign.exe"
$apksigner = Join-Path $btDir.FullName "apksigner.bat"
foreach ($tool in @($aapt2, $d8, $zipalign, $apksigner)) {
    if (-not (Test-Path $tool)) { throw "缺少 $tool" }
}

$platform = Get-ChildItem -Path (Join-Path $Sdk "platforms") -Directory -ErrorAction SilentlyContinue |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $platform) { throw "缺少 platforms/android-*" }
$androidJar = Join-Path $platform.FullName "android.jar"

$jdk = Get-ChildItem "C:\Program Files\Eclipse Adoptium" -Directory -ErrorAction SilentlyContinue |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $jdk) { throw "缺少 JDK" }
$javac = Join-Path $jdk.FullName "bin\javac.exe"
$keytool = Join-Path $jdk.FullName "bin\keytool.exe"
$java = Join-Path $jdk.FullName "bin\java.exe"

# d8.bat / apksigner.bat invoke java from PATH, so expose this JDK first.
$env:JAVA_HOME = $jdk.FullName
$env:PATH = (Join-Path $jdk.FullName "bin") + ";" + $env:PATH


Write-Host "build-tools : $($btDir.Name)"
Write-Host "platform    : $($platform.Name)"
Write-Host "jdk         : $($jdk.Name)"

# 1. resources + manifest
$baseApk = Join-Path $build "base.apk"
& $aapt2 link -o $baseApk --manifest (Join-Path $root "AndroidManifest.xml") `
    -I $androidJar --min-sdk-version 23 --target-sdk-version 35 `
    --version-code $VersionCode --version-name $VersionName
if ($LASTEXITCODE -ne 0) { throw "aapt2 link 失败" }

# 2. classes
$classes = Join-Path $build "classes"
New-Item -ItemType Directory -Force -Path $classes | Out-Null
$sources = Get-ChildItem -Path (Join-Path $root "src") -Recurse -Filter *.java | ForEach-Object { $_.FullName }
& $javac -encoding UTF-8 -source 8 -target 8 -nowarn -classpath $androidJar -d $classes @sources
if ($LASTEXITCODE -ne 0) { throw "javac 失败" }

# 3. dex
$dexDir = Join-Path $build "dex"
New-Item -ItemType Directory -Force -Path $dexDir | Out-Null
$classFiles = Get-ChildItem -Path $classes -Recurse -Filter *.class | ForEach-Object { $_.FullName }
& $d8 --release --min-api 23 --lib $androidJar --output $dexDir @classFiles
if ($LASTEXITCODE -ne 0) { throw "d8 失败" }

# 4. merge classes.dex into the apk
$withDex = Join-Path $build "withdex.apk"
Copy-Item $baseApk $withDex -Force
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::Open($withDex, "Update")
try {
    $entry = $zip.GetEntry("classes.dex")
    if ($entry) { $entry.Delete() }
    [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
        $zip, (Join-Path $dexDir "classes.dex"), "classes.dex") | Out-Null
} finally {
    $zip.Dispose()
}

# 5. align
$aligned = Join-Path $build "aligned.apk"
& $zipalign -p -f 4 $withDex $aligned
if ($LASTEXITCODE -ne 0) { throw "zipalign 失败" }

# 6. sign with a local debug key (not for distribution)
$keystore = Join-Path $root "debug.keystore"
if (-not (Test-Path $keystore)) {
    & $keytool -genkeypair -keystore $keystore -alias androiddebugkey `
        -storepass android -keypass android -keyalg RSA -keysize 2048 -validity 10000 `
        -dname "CN=chen_bot debug,O=chen_bot,C=CN"
    if ($LASTEXITCODE -ne 0) { throw "keytool 失败" }
}

$outPath = Join-Path $root $Out
& $apksigner sign --ks $keystore --ks-pass pass:android --key-pass pass:android `
    --out $outPath $aligned
if ($LASTEXITCODE -ne 0) { throw "apksigner 失败" }

& $apksigner verify --print-certs $outPath
if ($LASTEXITCODE -ne 0) { throw "签名校验失败" }

Write-Host ""
Write-Host "APK: $outPath"
Get-Item $outPath | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize
