param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference = 'Stop'
foreach ($name in 'kiki-gadget.exe','kiki-gadget-lite.exe','kiki-plugin.dll','kiki_runtime.dll') {
    $file = Join-Path $Directory $name
    $signature = Get-AuthenticodeSignature -LiteralPath $file
    if ($signature.Status -ne 'Valid' -or $signature.SignatureType -ne 'Authenticode' -or
        !$signature.SignerCertificate -or !$signature.TimeStamperCertificate) {
        throw "Expected a trusted embedded, timestamped signature on $name"
    }
}
