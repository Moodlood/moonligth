$scriptPath = Split-Path -Parent $MyInvocation.MyCommand.Path
$projectRoot = Split-Path -Parent $scriptPath
$exePath = Join-Path $projectRoot "deploy\moonlight.exe"

if (-not (Test-Path $exePath)) {
    Write-Host "Could not find moonlight.exe at $exePath" -ForegroundColor Red
    exit 1
}

$registryPath = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"
$name = "MoonlightVoiceAssistant"
# Start hidden
$value = "`"$exePath`" --hidden"

New-ItemProperty -Path $registryPath -Name $name -Value $value -PropertyType String -Force | Out-Null

Write-Host "Successfully registered Moonlight to run on Windows startup!" -ForegroundColor Green
Write-Host "Registry Key: $registryPath"
Write-Host "Value: $value"
