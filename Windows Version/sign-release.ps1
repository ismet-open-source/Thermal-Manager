param(
    [Parameter(Mandatory=$true)][string]$ExePath,
    [Parameter(Mandatory=$true)][string]$CertPath,
    [string]$TimestampServer = "http://timestamp.digicert.com"
)
signtool sign /fd SHA256 /f $CertPath /tr $TimestampServer /td SHA256 $ExePath
signtool verify /pa $ExePath
