<#
.SYNOPSIS
    Atualiza a cópia do Martins Unreal Claude dentro de um projeto.

.DESCRIPTION
    Copia o plugin deste repositório para Plugins\UnrealClaude do projeto e apaga Binaries e Intermediate
    dessa cópia, para a Unreal compilar tudo de novo. A pasta Source fica idêntica à do repositório: arquivos
    que não existem mais aqui são removidos de lá. São mantidos o CLAUDE.md do plugin e o node_modules da ponte.

.PARAMETER Projeto
    Pasta do projeto ou caminho do arquivo .uproject.

.PARAMETER Compilar
    Compila o projeto ao terminar (precisa ser um projeto C++).

.EXAMPLE
    .\Tools\AtualizarPlugin.ps1 -Projeto C:\Projetos\MeuJogo -Compilar
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string] $Projeto,
    [switch] $Compilar
)

$ErrorActionPreference = 'Stop'

function Copy-Tree([string] $From, [string] $To, [string[]] $Options) {
    & robocopy $From $To @Options /NFL /NDL /NJH /NJS /NP | Out-Null
    # Até 7 o robocopy terminou bem; de 8 em diante houve falha
    if ($LASTEXITCODE -ge 8) { throw "Falha ao copiar $From (robocopy $LASTEXITCODE)." }
}

# Projeto
$item = Get-Item -LiteralPath $Projeto
$uproject = if ($item.PSIsContainer) { @(Get-ChildItem -LiteralPath $item.FullName -Filter *.uproject) } else { @($item) }
if ($uproject.Count -ne 1 -or $uproject[0].Extension -ne '.uproject') {
    throw "Informe a pasta de um projeto com um arquivo .uproject, ou o próprio .uproject."
}
$uproject = $uproject[0]

$origem = Join-Path (Split-Path $PSScriptRoot -Parent) 'UnrealClaude'
$destino = Join-Path $uproject.DirectoryName 'Plugins\UnrealClaude'
if (-not (Test-Path -LiteralPath (Join-Path $origem 'UnrealClaude.uplugin'))) { throw "Plugin não encontrado em $origem." }

if (Test-Path -LiteralPath $destino) {
    # Num link, copiar e apagar atingiria a pasta original
    if ((Get-Item -LiteralPath $destino -Force).LinkType) { throw "$destino é um link, não uma cópia. Não há o que atualizar." }
    if (-not (Test-Path -LiteralPath (Join-Path $destino 'UnrealClaude.uplugin'))) { throw "$destino existe, mas não é uma cópia do plugin." }
}
if (Get-Process -Name 'UnrealEditor*' -ErrorAction SilentlyContinue) { throw 'Feche o Unreal Editor antes de atualizar o plugin.' }

# Copiar
$versao = (Get-Content -LiteralPath (Join-Path $origem 'UnrealClaude.uplugin') -Raw -Encoding UTF8 | ConvertFrom-Json).VersionName
Write-Host "Atualizando $destino para a versão $versao..."
Copy-Tree (Join-Path $origem 'Source') (Join-Path $destino 'Source') @('/MIR')
Copy-Tree $origem $destino @('/E', '/XD', 'Source', 'Binaries', 'Intermediate', 'Saved', 'node_modules', '.git', '/XF', 'CLAUDE.md', '.git')

foreach ($pasta in 'Binaries', 'Intermediate') {
    $alvo = Join-Path $destino $pasta
    if (Test-Path -LiteralPath $alvo) { Remove-Item -LiteralPath $alvo -Recurse -Force }
}

$ponte = Join-Path $destino 'Resources\mcp-bridge'
if (-not (Test-Path -LiteralPath (Join-Path $origem 'Resources\mcp-bridge\index.js'))) {
    Write-Warning 'A ponte MCP não foi copiada: a pasta dela está vazia neste repositório. Rode "git submodule update --init" e execute o script de novo.'
} elseif (-not (Test-Path -LiteralPath (Join-Path $ponte 'node_modules'))) {
    Write-Warning "Faltam as dependências da ponte MCP. Rode npm install em $ponte"
}

# Compilar
if (-not $Compilar) {
    Write-Host 'Pronto. Compile o projeto antes de abrir o editor (ou aceite recompilar quando ele perguntar).'
    exit 0
}
$engine = (Get-Content -LiteralPath $uproject.FullName -Raw -Encoding UTF8 | ConvertFrom-Json).EngineAssociation
$raiz = (Get-ItemProperty -Path "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$engine" -ErrorAction SilentlyContinue).InstalledDirectory
if (-not $raiz) { $raiz = (Get-ItemProperty -Path 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).$engine }
if (-not $raiz) { throw "O plugin foi copiado, mas a Unreal Engine '$engine' não foi encontrada para compilar." }

& (Join-Path $raiz 'Engine\Build\BatchFiles\Build.bat') "$($uproject.BaseName)Editor" Win64 Development "-Project=$($uproject.FullName)" -WaitMutex
if ($LASTEXITCODE -ne 0) { throw "O plugin foi copiado, mas a compilação falhou (código $LASTEXITCODE)." }
Write-Host 'Pronto. Plugin atualizado e compilado.'
