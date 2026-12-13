param([string]$ProjDir)

$proj = (Resolve-Path $ProjDir).Path.TrimEnd('\', '/')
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
$nomesPosiveis = @("barba_branca_$versao.nnue", "$versao.nnue")

$encontradoFull = $null
foreach ($nomeArquivo in $nomesPosiveis) {
    $candidatos = @(
        "Melhores_Redes\1024_Neuronios\$nomeArquivo",
        "Melhores_Redes\512_Neuronios\$nomeArquivo",
        "Melhores_Redes\256_Neuronios\$nomeArquivo",
        "Melhores_Redes\$nomeArquivo",
        $nomeArquivo
    )
    foreach ($rel in $candidatos) {
        $full = Join-Path $proj $rel
        if (Test-Path $full) { $encontradoFull = $full; break }
    }
    if ($encontradoFull) { break }

    $redesDir = Join-Path $proj "Melhores_Redes"
    if (Test-Path $redesDir) {
        $rec = Get-ChildItem -Path $redesDir -Recurse -Filter $nomeArquivo -File -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($rec) { $encontradoFull = $rec.FullName; break }
    }
}

if ($encontradoFull) {
    if ($encontradoFull.StartsWith($proj + "\", [System.StringComparison]::OrdinalIgnoreCase)) {
        $encontradoRel = $encontradoFull.Substring($proj.Length + 1)
    }
    else {
        $encontradoRel = $encontradoFull
    }

    if ([string]::IsNullOrWhiteSpace($encontradoRel)) {
        Write-Host "[PreBuild] ERRO: caminho relativo vazio para $encontradoFull"
        exit 1
    }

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
    $novoConteudo = "// Sem NNUE embutida ($versao nao encontrada)`r`n"
    $atual = if (Test-Path $rcPath) { Get-Content -Path $rcPath -Raw } else { "" }
    if ($atual -ne $novoConteudo) {
        [System.IO.File]::WriteAllText($rcPath, $novoConteudo, [System.Text.Encoding]::ASCII)
    }
    Write-Host "[PreBuild] AVISO: $versao nao encontrada. Compilando SEM rede embutida."
}