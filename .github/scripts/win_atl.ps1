$ErrorActionPreference = 'Stop'
$installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
$vswhere = Join-Path $installer 'vswhere.exe'
$setup = Join-Path $installer 'setup.exe'
$toolsComponent = 'Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64'
$atlComponent = 'Microsoft.VisualStudio.Component.VC.14.44.17.14.ATL'
$vsPath = @(& $vswhere -latest -products '*' -requires $toolsComponent -property installationPath)[0]
if (-not $vsPath) { throw "No Visual Studio instance provides $toolsComponent." }
$toolset = Get-ChildItem (Join-Path $vsPath 'VC\Tools\MSVC') -Directory |
	Where-Object { $_.Name -like '14.44.*' } |
	Sort-Object Name -Descending |
	Select-Object -First 1
if (-not $toolset) { throw 'The selected Visual Studio instance has no 14.44 toolset.' }
"VCVARS64=$vsPath\VC\Auxiliary\Build\vcvars64.bat" >> $env:GITHUB_ENV
$header = Join-Path $toolset.FullName 'atlmfc\include\atlbase.h'
if (-not (Test-Path $header)) {
	$process = Start-Process -FilePath $setup -Wait -PassThru -ArgumentList @(
		'modify', '--installPath', "`"$vsPath`"", '--add', $atlComponent,
		'--quiet', '--norestart', '--nocache'
	)
	if ($process.ExitCode -notin @(0, 3010)) { throw "Visual Studio Installer exited with $($process.ExitCode)." }
}
if (-not (Test-Path $header)) { throw "ATL for 14.44 was not installed at $header." }
