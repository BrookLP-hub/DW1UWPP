param(
    [Parameter(Mandatory=$false)][string]$Repo = 'BrookLP-hub/DW1UWPP',
    [Parameter(Mandatory=$false)][string]$OutputDir = (Join-Path $env:USERPROFILE '.dw1uwp\signing'),
    [Parameter(Mandatory=$false)][switch]$Force
)

$ErrorActionPreference = 'Stop'
$PSDefaultParameterValues['*:ErrorAction'] = 'Stop'

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'GitHub CLI gh is required.' }
if ((Test-Path $OutputDir) -and -not $Force) {
    throw "Output directory already exists: $OutputDir. Use -Force only if you intend to rotate this identity."
}
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

$passwordBytes = [byte[]]::new(32)
$random = [System.Security.Cryptography.RandomNumberGenerator]::Create()
$random.GetBytes($passwordBytes)
$random.Dispose()
$password = [Convert]::ToBase64String($passwordBytes)
$securePassword = ConvertTo-SecureString $password -AsPlainText -Force

$certificate = New-SelfSignedCertificate -Type Custom -Subject 'CN=DW1UWP Dev' `
    -KeyUsage DigitalSignature -KeyExportPolicy Exportable `
    -FriendlyName 'DW1UWP UWP signing' `
    -CertStoreLocation 'Cert:\CurrentUser\My' `
    -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}')

$pfxPath = Join-Path $OutputDir 'DW1UWP-dev.pfx'
$cerPath = Join-Path $OutputDir 'DW1UWP-dev.cer'
$passwordPath = Join-Path $OutputDir 'password.txt'
Export-PfxCertificate -Cert $certificate -FilePath $pfxPath -Password $securePassword | Out-Null
Export-Certificate -Cert $certificate -FilePath $cerPath -Type CERT | Out-Null

$base64 = [Convert]::ToBase64String([IO.File]::ReadAllBytes($pfxPath))
$base64 | gh secret set DW1UWP_PFX --repo $Repo
$password | gh secret set DW1UWP_PFX_PASSWORD --repo $Repo
[IO.File]::WriteAllText($passwordPath, $password)

Write-Host "Created local signing identity for CN=DW1UWP Dev."
Write-Host "PFX: $pfxPath"
Write-Host "Public CER: $cerPath"
Write-Host "Local password file: $passwordPath (private; never commit or share it)."
Write-Host "GitHub secrets DW1UWP_PFX and DW1UWP_PFX_PASSWORD were set in $Repo."
