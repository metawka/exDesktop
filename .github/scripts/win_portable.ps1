$ErrorActionPreference = 'Stop'
$work = $env:GITHUB_WORKSPACE
$source = Join-Path $work 'tdesktop'
$release = Join-Path $source 'out\Release'
$header = Get-Content (Join-Path $source 'Telegram\SourceFiles\core\version.h') -Raw
$update = Get-Content (Join-Path $source 'Telegram\SourceFiles\exd\exd_update.cpp') -Raw
$base = [regex]::Match($header, 'AppVersionStr\s*=\s*"([^"]+)"').Groups[1].Value
$build = [regex]::Match($update, 'kExdBuild\s*=\s*(\d+);').Groups[1].Value
if (-not $base -or -not $build) { throw 'Version was not found' }
$version = "$base.$build"
$short = (git -C $source rev-parse --short HEAD).Trim()
$name = "exDesktop-portable-x64.$version-$short"

$portable = Join-Path $work 'portable'
New-Item -ItemType Directory -Path $portable -Force | Out-Null
Copy-Item (Join-Path $release 'Telegram.exe') $portable
Copy-Item (Join-Path $release 'modules') $portable -Recurse
Copy-Item (Join-Path $release 'python') $portable -Recurse

$python = Join-Path $portable 'python'
Set-Content (Join-Path $python 'python311._pth') "python311.zip`r`n.`r`nLib\site-packages`r`nimport site`r`n" -NoNewline
python -m pip install --disable-pip-version-check --target (Join-Path $python 'Lib\site-packages') `
	--platform win_amd64 --python-version 3.11 --implementation cp --only-binary=:all: `
	requests beautifulsoup4 lxml pillow PyYAML packaging
if ($LASTEXITCODE -ne 0) { throw 'pip failed for site-packages' }

$tgws = Join-Path $python 'tgws'
Copy-Item (Join-Path $source 'Telegram\SourceFiles\exd\tgws') $tgws -Recurse -Force
python -m pip install --disable-pip-version-check --target (Join-Path $tgws 'lib') `
	--platform win_amd64 --python-version 3.11 --implementation cp --only-binary=:all: `
	'httpx[http2]' certifi typing_extensions cryptography
if ($LASTEXITCODE -ne 0) { throw 'pip failed for tgws' }

Get-ChildItem $portable -Recurse -Directory -Filter '__pycache__' | Remove-Item -Recurse -Force
Compress-Archive -Path (Join-Path $portable '*') -DestinationPath (Join-Path $work "$name.zip") -Force
Get-Item (Join-Path $work "$name.zip")
