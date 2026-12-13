param([string]$ProjDir)

$proj = (Resolve-Path $ProjDir).Path
$cppPath = Join-Path $proj "src\Barba_Branca.cpp"
$rcPath  = Join-Path $proj "Barba_Branca.rc"

if (-not (Test-Path $cppPath)) {
    Write-Host "[PreBuild] ERRO: src\Barba_Branca.cpp nao encontrado."
    exit 0
}

$cppText = Get-Content -Path $cppPath -Raw -Encoding UTF8
$m = [regex]::Match($cppText, 'std::string\s+versao\s*=\s*"([^"]+)"')
if (-not $m.Success) {
    Write-Host "[PreBuild] AVISO: variavel 'versao' nao encontrada em Barba_Branca.cpp."
    exit 0
}

$versao = $m.Groups[1].Value
$nomeArquivo = "barba_branca_$versao.nnue"

$candidatos = @(
    "Melhores_Redes\1024_Neuronios\$nomeArquivo",
    "Melhores_Redes\512_Neuronios\$nomeArquivo",
    "Melhores_Redes\$nomeArquivo",
    $nomeArquivo
)

$encontradoRel = $null
$encontradoFull = $null
foreach ($rel in $candidatos) {
    $full = Join-Path $proj $rel
    if (Test-Path $full) {
        $encontradoRel = $rel
        $encontradoFull = $full
        break
    }
}

if ($encontradoRel) {
    $rcRel = $encontradoRel.Replace('\', '\\')
    $novoConteudo = "101 RCDATA `"$rcRel`"`r`n"
    $precisaEscrever = $true
    if (Test-Path $rcPath) {
        $atual = Get-Content -Path $rcPath -Raw
        $tsRc = (Get-Item $rcPath).LastWriteTimeUtc
        $tsNnue = (Get-Item $encontradoFull).LastWriteTimeUtc
        if ($atual -eq $novoConteudo -and $tsRc -ge $tsNnue) {
            $precisaEscrever = $false
        }
    }
    if ($precisaEscrever) {
        [System.IO.File]::WriteAllText($rcPath, $novoConteudo, [System.Text.Encoding]::ASCII)
    }
    Write-Host "[PreBuild] NNUE v=$versao encontrada -> embutindo: $encontradoRel"
}
else {
    $novoConteudo = "// Sem NNUE embutida ($nomeArquivo nao encontrada)`r`n"
    $atual = if (Test-Path $rcPath) { Get-Content -Path $rcPath -Raw } else { "" }
    if ($atual -ne $novoConteudo) {
        [System.IO.File]::WriteAllText($rcPath, $novoConteudo, [System.Text.Encoding]::ASCII)
    }
    Write-Host "[PreBuild] AVISO: $nomeArquivo nao encontrada. Compilando SEM rede embutida."
}