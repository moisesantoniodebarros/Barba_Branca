param(
    [string]$ProjDir,
    [string]$TargetPath
)

$proj = (Resolve-Path $ProjDir).Path
$cppPath = Join-Path $proj "src\Barba_Branca.cpp"
if (-not (Test-Path $cppPath)) {
    Write-Host "[PostBuild] ERRO: src\Barba_Branca.cpp nao encontrado."
    exit 0
}
if (-not (Test-Path $TargetPath)) {
    Write-Host "[PostBuild] ERRO: TargetPath nao encontrado: $TargetPath"
    exit 0
}

$cppText = Get-Content -Path $cppPath -Raw -Encoding UTF8
$m = [regex]::Match($cppText, 'std::string\s+versao\s*=\s*"([^"]+)"')
if (-not $m.Success) {
    Write-Host "[PostBuild] AVISO: variavel 'versao' nao encontrada."
    exit 0
}

$versao = $m.Groups[1].Value -replace '[\\/:*?"<>|]', '_'
$outDir = Split-Path -Parent $TargetPath
$destPath = Join-Path $outDir "Barba_Branca_$versao.exe"
Copy-Item -Path $TargetPath -Destination $destPath -Force
Write-Host "[PostBuild] Executavel gerado: $destPath"