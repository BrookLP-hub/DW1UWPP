param(
    [Parameter(Mandatory=$true)][string]$RepoRoot,
    [Parameter(Mandatory=$true)][string]$OutDir,
    [Parameter(Mandatory=$false)][ValidateRange(0, 65535)][int]$PackageBuild = 0
)

$ErrorActionPreference = 'Stop'
$PSDefaultParameterValues['*:ErrorAction'] = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$App = Join-Path $RepoRoot 'app'
$Native = Join-Path $RepoRoot 'native'
$Work = "$OutDir.work"
$Gen = Join-Path $Work 'gen'
$ObjDir = Join-Path $Work 'obj'
$Layout = $OutDir
$BuildRoot = Split-Path $Layout -Parent
$Name = 'DW1UWP'
New-Item -ItemType Directory -Force -Path $Work, $Gen, $ObjDir, $Layout, $BuildRoot | Out-Null

$KitsRoot = ${env:WindowsSdkDir}
if (-not $KitsRoot) { $KitsRoot = 'C:\Program Files (x86)\Windows Kits\10\' }
$SdkVersion = '10.0.26100.0'
if (-not (Test-Path "$KitsRoot\bin\$SdkVersion")) {
    $SdkVersion = Get-ChildItem "$KitsRoot\bin" -Directory |
        Where-Object { $_.Name -match '^10\.0\.' } |
        Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty Name
}
if (-not $SdkVersion) { throw "No Windows SDK found under $KitsRoot\bin" }
$SdkBin = "$KitsRoot\bin\$SdkVersion\x64"
$SdkInclude = "$KitsRoot\Include\$SdkVersion"
$SdkUnion = "$KitsRoot\UnionMetadata\$SdkVersion"
$SdkRefs = "$KitsRoot\References\$SdkVersion"
$Midlrt = "$SdkBin\midlrt.exe"
$CppWinRTExe = "$SdkBin\cppwinrt.exe"
$MakeAppx = "$SdkBin\makeappx.exe"
$SignTool = "$SdkBin\signtool.exe"
foreach ($tool in @($Midlrt, $CppWinRTExe, $MakeAppx, $SignTool)) {
    if (-not (Test-Path $tool)) { throw "SDK tool not found: $tool" }
}
Write-Host "Using Windows SDK $SdkVersion"

Write-Host '=== 1. Locate and verify Microsoft VCLibs ==='
$FrameworkRoots = @(
    "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs",
    (Join-Path $KitsRoot 'ExtensionSDKs')
) | Select-Object -Unique
$FrameworkFiles = @()
foreach ($root in $FrameworkRoots) {
    if (Test-Path $root) {
        $FrameworkFiles += Get-ChildItem $root -Recurse -File -Filter 'Microsoft.VCLibs.140.00_*_x64__8wekyb3d8bbwe.appx' -ErrorAction SilentlyContinue
    }
}
$Framework = $FrameworkFiles |
    Where-Object { $_.FullName -notmatch '\\Debug\\' } |
    Sort-Object {
        if ($_.Name -match '_(\d+\.\d+\.\d+\.\d+)_x64__') { [version]($Matches[1]) } else { [version]'0.0.0.0' }
    } -Descending |
    Select-Object -First 1
$FrameworkSource = 'Windows SDK'
$FrameworkSha = ''
if (-not $Framework) {
    $FrameworkSource = 'pinned Microsoft-signed mirror'
    $FrameworkSha = '9c17b521f9d690a1f504da5108ed6eec5669eb3a8fd1331eef43e40d84e74283'
    $FrameworkUrl = 'https://raw.githubusercontent.com/harryeffinpotter/PC-Gaming-Redists/main/Microsoft.VCLibs.140.00_14.0.33519.0_x64.appx'
    $FallbackPath = Join-Path $Work 'Microsoft.VCLibs.140.00_14.0.33519.0_x64__8wekyb3d8bbwe.appx'
    Invoke-WebRequest -Uri $FrameworkUrl -OutFile $FallbackPath
    $actual = (Get-FileHash -Algorithm SHA256 $FallbackPath).Hash.ToLowerInvariant()
    if ($actual -ne $FrameworkSha) { throw "VCLibs framework SHA-256 mismatch: $actual" }
    $Framework = Get-Item $FallbackPath
}
if (-not $FrameworkSha) { $FrameworkSha = (Get-FileHash -Algorithm SHA256 $Framework.FullName).Hash.ToLowerInvariant() }
$Signature = Get-AuthenticodeSignature $Framework.FullName
if ($Signature.Status -ne 'Valid' -or $Signature.SignerCertificate.Subject -notmatch 'CN=Microsoft Corporation') {
    throw "VCLibs framework signature verification failed: $($Signature.Status) $($Signature.SignerCertificate.Subject)"
}
if ($Framework.Name -notmatch '^Microsoft\.VCLibs\.140\.00_(\d+\.\d+\.\d+\.\d+)_x64__8wekyb3d8bbwe\.appx$') {
    throw "Unexpected VCLibs framework filename: $($Framework.Name)"
}
$FrameworkVersion = $Matches[1]
$FrameworkOut = Join-Path $BuildRoot $Framework.Name
Copy-Item $Framework.FullName $FrameworkOut -Force
Write-Host "Verified Microsoft VCLibs $FrameworkVersion`: $($Framework.Name)"

Write-Host '=== 2. midlrt: app.idl -> dw1uwp.winmd ==='
$Winmd = Join-Path $Gen 'dw1uwp.winmd'
$Refs = @()
foreach ($contract in @('Windows.Foundation.FoundationContract', 'Windows.Foundation.UniversalApiContract')) {
    $refDir = "$SdkRefs\$contract"
    if (Test-Path $refDir) {
        Get-ChildItem $refDir -Recurse -Filter '*.winmd' | ForEach-Object {
            $Refs += '/reference'
            $Refs += $_.FullName
        }
    }
}
$MidlrtArgs = @(
    '/winrt', '/nomidl', '/no_cpp',
    '/metadata_dir', $SdkUnion,
    "/I", "$SdkInclude\winrt",
    "/I", "$SdkInclude\shared",
    "/I", "$SdkInclude\um",
    '/winmd', $Winmd
) + $Refs + @("$App\app.idl")
& $Midlrt @MidlrtArgs
if ($LASTEXITCODE -ne 0) { throw "midlrt failed with exit $LASTEXITCODE" }
if (-not (Test-Path $Winmd)) { throw "midlrt produced no dw1uwp.winmd" }

Write-Host '=== 3. cppwinrt projection ==='
$Stubs = Join-Path $Work 'stubs'
New-Item -ItemType Directory -Force -Path $Stubs | Out-Null
$CppWinRTArgs = @(
    '-input', $Winmd,
    '-reference', $SdkUnion,
    '-output', '.',
    '-component', $Stubs,
    '-name', 'dw1uwp',
    '-prefix'
)
Write-Host "  cppwinrt args: $($CppWinRTArgs -join ' ')"
Push-Location $Gen
try {
    & $CppWinRTExe @CppWinRTArgs 2>&1 | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "cppwinrt failed with exit $LASTEXITCODE" }
} finally {
    Pop-Location
}
Write-Host '  Gen contents after cppwinrt:'
Get-ChildItem $Gen -Recurse | ForEach-Object { Write-Host "    $($_.FullName.Substring($Gen.Length))" }
Write-Host '  Stubs contents after cppwinrt:'
Get-ChildItem $Stubs -Recurse | ForEach-Object { Write-Host "    $($_.FullName.Substring($Stubs.Length))" }
if (-not (Test-Path "$Gen\App.g.h") -or -not (Test-Path "$Gen\module.g.cpp")) {
    throw 'cppwinrt produced no App.g.h or module.g.cpp (see Gen and Stubs contents above)'
}

Write-Host '=== 4. Compile and link DW1UWP.exe ==='
$Sources = @(
    "$App\App.cpp",
    "$App\DiscProbe.cpp",
    "$App\GraphicsProbe.cpp",
    "$App\Logger.cpp",
    "$App\RuntimeProbe.cpp",
    "$App\WindowsFileSource.cpp",
    "$App\module.cpp",
    "$Native\src\disc.cpp",
    "$Native\src\hash.cpp"
)
$CommonArgs = @(
    '/nologo', '/W3', '/EHsc', '/std:c++20', '/MD',
    '/DWINAPI_FAMILY=WINAPI_FAMILY_APP',
    '/DUNICODE', '/D_UNICODE', '/DWIN32_LEAN_AND_MEAN', '/DNOMINMAX',
    "/I$Gen",
    "/I$App",
    "/I$Native\include",
    "/I$SdkInclude\um",
    "/I$SdkInclude\shared",
    "/I$SdkInclude\winrt",
    "/I$SdkInclude\cppwinrt",
    '/c'
)
$Objects = @()
foreach ($src in $Sources) {
    $obj = Join-Path $ObjDir ([IO.Path]::GetFileNameWithoutExtension($src) + '.obj')
    Write-Host "  cl $src"
    & cl.exe @CommonArgs "/Fo$obj" $src
    if ($LASTEXITCODE -ne 0) { throw "cl.exe failed on $src" }
    $Objects += $obj
}

$ExePath = Join-Path $Layout "$Name.exe"
$UmLib = "$KitsRoot\Lib\$SdkVersion\um\x64"
$UcrtLib = "$KitsRoot\Lib\$SdkVersion\ucrt\x64"
$LinkArgs = @(
    '/nologo',
    "/OUT:$ExePath",
    '/APPCONTAINER',
    '/SUBSYSTEM:WINDOWS,6.02',
    'WindowsApp.lib',
    'd3d11.lib',
    'dxgi.lib',
    "/LIBPATH:$UmLib",
    "/LIBPATH:$UcrtLib"
)
if (${env:VCToolsInstallDir}) {
    $LinkArgs += "/LIBPATH:${env:VCToolsInstallDir}\lib\x64\store"
    $LinkArgs += "/LIBPATH:${env:VCToolsInstallDir}\lib\x64\store\references"
}
$LinkArgs += $Objects
& link.exe @LinkArgs
if ($LASTEXITCODE -ne 0) { throw "link.exe failed with exit $LASTEXITCODE" }
if (-not (Test-Path $ExePath)) { throw 'link produced no executable' }

Write-Host '=== 5. Assemble package layout ==='
$PackageVersion = "0.1.$PackageBuild.0"
$ManifestText = Get-Content "$App\AppxManifest.xml" -Raw
if (-not $ManifestText.Contains('Version="0.1.0.0"')) { throw 'Expected manifest version was not found' }
$ManifestText = $ManifestText.Replace('Version="0.1.0.0"', "Version=`"$PackageVersion`"")
$ManifestText = $ManifestText.Replace('VCLIBS_MIN_VERSION', $FrameworkVersion)
Set-Content -Path "$Layout\AppxManifest.xml" -Value $ManifestText -NoNewline
Copy-Item $Winmd $Layout
Copy-Item "$App\Assets" "$Layout\Assets" -Recurse

$BuildInfoPath = Join-Path $BuildRoot 'dw1-build-info.txt'
$BuildInfo = @(
    "packageVersion=$PackageVersion",
    "identity=BrookLP-hub.DW1UWP",
    "publisher=CN=DW1UWP Dev",
    "vclibsFramework=$($Framework.Name)",
    "vclibsMinVersion=$FrameworkVersion",
    "vclibsSource=$FrameworkSource",
    "vclibsSha256=$FrameworkSha",
    'vclibsSignature=Microsoft Corporation verified',
    'capabilities=expandedResources',
    'codeGeneration=false',
    'resultFile=dw1-result.txt',
    'discResultFile=dw1-disc-result.json',
    'logFile=dw1.log',
    'assetScan=PENDING',
    'verification=Windows CI build only; not console-verified'
)
Set-Content -Path $BuildInfoPath -Value $BuildInfo

Write-Host '=== Scanning final layout for prohibited game assets ==='
$ForbiddenLayout = Get-ChildItem $Layout -Recurse -File | Where-Object {
    $relative = $_.FullName.Substring($Layout.Length).TrimStart('\', '/')
    $isOwnAppIcon = $relative -match '(?i)^Assets[\\/]'
    -not $isOwnAppIcon -and (
        $relative -match '(?i)(^|[\\/])(gfx|patches|files|isos|mods)([\\/]|$)' -or
        $_.Extension -match '(?i)^\.(iso|bin|cue|img|rom|mp4|avi|mkv|png|jpe?g|gif|bmp|wav|ogg|flac|ttf|otf)$'
    )
}
if ($ForbiddenLayout) {
    $ForbiddenLayout | ForEach-Object { Write-Host "Forbidden layout asset: $($_.FullName)" }
    throw 'Final MSIX layout contains prohibited game assets'
}
$BuildInfo = $BuildInfo | ForEach-Object { if ($_ -eq 'assetScan=PENDING') { 'assetScan=PASS' } else { $_ } }
Set-Content -Path $BuildInfoPath -Value $BuildInfo
Get-ChildItem $Layout | Select-Object Name, Length

Write-Host '=== 6. Pack and sign with an ephemeral non-exportable certificate ==='
$MsixPath = Join-Path $BuildRoot "$Name.msix"
& $MakeAppx pack /d $Layout /p $MsixPath
if ($LASTEXITCODE -ne 0) { throw "makeappx failed with exit $LASTEXITCODE" }
$Certificate = $null
try {
    $Certificate = New-SelfSignedCertificate -Type Custom -Subject 'CN=DW1UWP Dev' `
        -KeyAlgorithm RSA -KeyLength 3072 -HashAlgorithm SHA256 `
        -KeyUsage DigitalSignature -KeyExportPolicy NonExportable `
        -NotAfter (Get-Date).AddDays(7) `
        -FriendlyName 'DW1UWP ephemeral Dev Mode signing' `
        -CertStoreLocation 'Cert:\CurrentUser\My' `
        -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}')
    & $SignTool sign /fd SHA256 /sha1 $Certificate.Thumbprint $MsixPath
    if ($LASTEXITCODE -ne 0) { throw "signtool failed with exit $LASTEXITCODE" }
    $SigningThumbprint = $Certificate.Thumbprint
    $Signature = Get-AuthenticodeSignature $MsixPath
    if ($null -eq $Signature.SignerCertificate -or $Signature.SignerCertificate.Thumbprint -ne $SigningThumbprint) {
        throw 'Signed MSIX signer certificate does not match the ephemeral certificate.'
    }
    $CerPath = Join-Path $BuildRoot 'DW1UWP-dev.cer'
    [IO.File]::WriteAllBytes($CerPath, $Certificate.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Cert))
} finally {
    if ($null -ne $Certificate) {
        Remove-Item -Path "Cert:\CurrentUser\My\$($Certificate.Thumbprint)" -Force
        $Certificate.Dispose()
    }
}
Add-Content -Path $BuildInfoPath -Value @(
    'signing=ephemeral CI certificate; non-exportable private key removed',
    "signingThumbprint=$SigningThumbprint",
    'signingScope=Dev Mode only; install the matching public CER with this build'
)

$SumsPath = Join-Path $BuildRoot 'SHA256SUMS.txt'
$SumLines = foreach ($file in @($MsixPath, $CerPath, $FrameworkOut, $BuildInfoPath)) {
    $hash = (Get-FileHash -Algorithm SHA256 $file).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $file -Leaf)"
}
Set-Content -Path $SumsPath -Value $SumLines
Write-Host "=== Done: $MsixPath ==="
Write-Host "=== Framework: $FrameworkOut ==="
Write-Host "=== SHA-256: $SumsPath ==="
