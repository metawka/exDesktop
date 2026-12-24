param(
	[string]$Version = '',
	[switch]$Pre,
	[switch]$List,
	[switch]$Yes,
	[switch]$Portable,
	[string]$Dir = '',
	[switch]$NoShortcut,
	[switch]$NoTgws,
	[switch]$Ayu,
	[switch]$NoAyu,
	[switch]$Launch,
	[ValidateSet('', 'ru', 'en')][string]$Lang = '',
	[switch]$DryRun
)

& {
	$ErrorActionPreference = 'Stop'
	$ProgressPreference = 'SilentlyContinue'
	$repo = 'metawka/exDesktop'
	$api = "https://api.github.com/repos/$repo"
	$downloads = "https://github.com/$repo/releases/download/"
	$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{7D324782-E0D8-4A3C-BCF8-ECABD916542F}_is1'
	$agent = 'exDesktop-installer'

	# Look
	$isRussian = if ($Lang) { $Lang -eq 'ru' } else { (Get-UICulture).TwoLetterISOLanguageName -eq 'ru' }
	$esc = [string][char]27
	$ansi = [bool]$Host.UI.SupportsVirtualTerminal -and -not [Console]::IsOutputRedirected
	$color = $ansi -and -not $env:NO_COLOR
	function Get-Style([string]$Code) { if ($color) { "$esc[$Code" + 'm' } else { '' } }
	$off = Get-Style '0'
	$bold = Get-Style '1'
	$dim = Get-Style '38;5;244'
	$accent = Get-Style '38;5;69'
	$pill = Get-Style '48;5;69;38;5;231;1'
	$green = Get-Style '38;5;71'
	$yellow = Get-Style '38;5;172'
	$red = Get-Style '38;5;167'

	function Get-Text([string]$English, [string]$Russian) {
		if ($isRussian) { $Russian } else { $English }
	}

	function Write-Text([string]$Text) { [Console]::Write($Text) }

	function Stop-Install([string]$English, [string]$Russian) {
		throw [InvalidOperationException]::new((Get-Text $English $Russian))
	}

	# State
	$state = @{
		Screen = $false
		Portable = [bool]$Portable
		Shortcut = -not $NoShortcut
		Tgws = -not $NoTgws
		Ayu = [bool]$Ayu
		Launch = [bool]$Launch
		Versions = @()
		Tab = [int][bool]$Pre
		Cursor = 0
		Top = 0
	}

	# Folders
	$installed = Get-ItemProperty -LiteralPath $uninstallKey -ErrorAction SilentlyContinue
	$installedDir = ''
	$installedVersion = ''
	if ($installed -and $installed.InstallLocation) {
		$installedDir = $installed.InstallLocation.TrimEnd('\')
		$installedExe = Join-Path $installedDir 'Telegram.exe'
		if (Test-Path -LiteralPath $installedExe) {
			$installedVersion = (Get-Item -LiteralPath $installedExe).VersionInfo.ProductVersion -replace '(\.0)+$'
		}
	}

	function Get-TargetDir {
		if ($Dir) { return $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Dir).TrimEnd('\') }
		if ($state.Portable) { return (Join-Path $env:USERPROFILE 'exDesktop') }
		if ($installedDir) { return $installedDir }
		Join-Path $env:APPDATA 'exDesktop'
	}

	function Get-DataVersion {
		$file = Join-Path (Get-TargetDir) 'tdata\key_datas'
		if (-not (Test-Path -LiteralPath $file)) { return 0 }
		try {
			$stream = [IO.File]::Open($file, 'Open', 'Read', 'ReadWrite, Delete')
			try {
				$bytes = New-Object byte[] 8
				if ($stream.Read($bytes, 0, 8) -lt 8) { return 0 }
				[BitConverter]::ToInt32($bytes, 4)
			} finally { $stream.Dispose() }
		} catch { 0 }
	}

	function Test-Downgrade($Item) {
		$parts = $Item.Version -split '\.'
		$number = [int]$parts[0] * 1000000 + [int]$parts[1] * 1000 + [int]($parts[2] -replace '\D')
		(Get-DataVersion) -gt $number
	}

	function Test-Running {
		$exe = Join-Path (Get-TargetDir) 'Telegram.exe'
		[bool](Get-Process -Name Telegram -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })
	}

	function Assert-TargetDir {
		$target = Get-TargetDir
		$official = @(
			(Join-Path $env:APPDATA 'Telegram Desktop')
			foreach ($root in 'HKCU:', 'HKLM:') {
				$key = "$root\Software\Microsoft\Windows\CurrentVersion\Uninstall\{53F49750-6209-4FBF-9CA8-7A333C87D1ED}_is1"
				$entry = Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue
				if ($entry -and $entry.InstallLocation) { $entry.InstallLocation.TrimEnd('\') }
			}
		)
		if ($official -contains $target -or (Split-Path $target -Leaf) -eq 'Telegram Desktop') {
			Stop-Install 'Telegram Desktop is installed in this folder, choose another one' 'В этой папке установлен Telegram Desktop, выберите другую'
		}
		if (-not $state.Portable) { return }
		if ($installedDir -and $target -eq $installedDir) {
			Stop-Install 'The installed version is located in this folder, choose another one' 'В этой папке находится установленная версия, выберите другую'
		}
		if ((Test-Path -LiteralPath $target) -and (Get-ChildItem -LiteralPath $target -Force | Select-Object -First 1) `
			-and -not (Test-Path -LiteralPath (Join-Path $target 'exd.map'))) {
			Stop-Install "$target contains other files, choose another folder" "В папке $target есть другие файлы, выберите другую"
		}
		if (Test-Running) {
			Stop-Install 'exDesktop is running from this folder, close it first' 'exDesktop запущен из этой папки, сначала закройте его'
		}
	}

	function Get-StoredAyu {
		$file = Join-Path (Get-TargetDir) 'exd_install.conf'
		if (Test-Path -LiteralPath $file) {
			$match = [regex]::Match([IO.File]::ReadAllText($file), '(?m)^ayu=([01])')
			if ($match.Success) { return $match.Groups[1].Value -eq '1' }
		}
		$null
	}

	function Sync-Ayu {
		if ($Ayu -or $NoAyu) { return }
		$stored = Get-StoredAyu
		$state.Ayu = if ($null -ne $stored) { $stored } else { $false }
	}

	# Versions
	function Get-Asset($Release, [string]$Head, [string]$Tail) {
		foreach ($asset in $Release.assets) {
			if ($asset.state -eq 'uploaded' -and $asset.name.StartsWith($Head) -and $asset.name.EndsWith($Tail)) {
				return @{
					Name = $asset.name
					Url = $asset.browser_download_url
					Size = [long]$asset.size
					Hash = ([string]$asset.digest) -replace '^sha256:'
				}
			}
		}
	}

	function Update-Versions {
		try {
			$releases = Invoke-RestMethod -Uri "$api/releases?per_page=30" -UserAgent $agent -TimeoutSec 30
		} catch {
			Stop-Install 'GitHub did not return the list of versions, try again later' 'GitHub не вернул список версий, повторите позже'
		}
		$state.Versions = @(foreach ($release in $releases) {
			if ($release.draft -or $release.tag_name -notmatch '^v?\d+\.\d+\.\d+[\w.]*$') { continue }
			[pscustomobject]@{
				Version = $release.tag_name -replace '^v'
				Pre = [int][bool]$release.prerelease
				Date = ([datetime]$release.published_at).ToString('dd.MM.yyyy', [Globalization.CultureInfo]::InvariantCulture)
				Setup = Get-Asset $release 'exDesktop-setup-x64.' '.exe'
				Zip = Get-Asset $release 'exDesktop-portable-x64.' '.zip'
			}
		})
	}

	function Get-Package($Item) { if ($state.Portable) { $Item.Zip } else { $Item.Setup } }

	function Get-Status($Item) {
		if ($Item.Version -eq $installedVersion) { return @($accent, (Get-Text 'Installed' 'Установлена')) }
		if ($Item.Setup -and $Item.Zip) { return @($green, (Get-Text 'Available' 'Доступна')) }
		if ($Item.Setup) { return @($green, (Get-Text 'Installer only' 'Только установщик')) }
		if ($Item.Zip) { return @($green, (Get-Text 'Portable only' 'Только портативная')) }
		@($dim, (Get-Text 'No file' 'Нет файла'))
	}

	function Get-TabItems { @($state.Versions | Where-Object { $_.Pre -eq $state.Tab }) }

	function Reset-Cursor {
		$items = @(Get-TabItems)
		$state.Cursor = 0
		$state.Top = 0
		for ($i = 0; $i -lt $items.Count; $i++) {
			if (Get-Package $items[$i]) { $state.Cursor = $i; break }
		}
	}

	# Screen
	function Enter-Screen {
		Write-Text "$esc[?1049h$esc[?25l$esc[2J"
		[Console]::TreatControlCAsInput = $true
		$state.Screen = $true
	}

	function Exit-Screen {
		if ($state.Screen) {
			Write-Text "$esc[?25h$esc[?1049l"
			[Console]::TreatControlCAsInput = $false
			$state.Screen = $false
		}
	}

	function Read-MenuKey {
		$pressed = [Console]::ReadKey($true)
		if ([int]$pressed.KeyChar -eq 3) { return 'Q' }
		if ('qй'.Contains([string][char]::ToLowerInvariant($pressed.KeyChar))) { return 'Q' }
		if ('rк'.Contains([string][char]::ToLowerInvariant($pressed.KeyChar))) { return 'R' }
		[string]$pressed.Key
	}

	function Show-Frame([string[]]$Lines) {
		$body = ($Lines | ForEach-Object { "  $_$off$esc[K" }) -join "`r`n"
		Write-Text "$esc[H$esc[K`r`n$body$esc[J"
	}

	function Get-Header([int]$Step) {
		"$bold$accent" + 'exDesktop'
		$title = Get-Text 'Installation for Windows x64' 'Установка для Windows x64'
		if ($installedVersion) { $title += Get-Text ", installed version $installedVersion" ", установлена версия $installedVersion" }
		"$dim$title"
		''
		$first = Get-Text 'Version' 'Версия'
		$second = Get-Text 'Components' 'Компоненты'
		$third = Get-Text 'Installation' 'Установка'
		if ($Step -eq 1) {
			"$accent● $bold$first$off $dim──── ○ $second ──── ○ $third"
		} else {
			"$green√$off $first $accent──── ● $bold$second$off $dim──── ○ $third"
		}
		''
	}

	function Get-DowngradeText {
		"$yellow▲ " + (Get-Text 'Older than the saved data, a new login will be required' 'Старше сохранённых данных, потребуется повторный вход')
	}

	function Show-Versions {
		$items = @(Get-TabItems)
		$visible = [Math]::Max(3, [Math]::Min(10, [Console]::WindowHeight - 16))
		if ($state.Cursor -lt $state.Top) { $state.Top = $state.Cursor }
		if ($state.Cursor -ge $state.Top + $visible) { $state.Top = $state.Cursor - $visible + 1 }
		$lines = @(Get-Header 1)
		$tabs = @((Get-Text 'Stable' 'Стабильные'), (Get-Text 'Pre-releases' 'Предварительные'))
		$lines += (0..1 | ForEach-Object { $(if ($_ -eq $state.Tab) { $pill } else { $dim }) + " $($tabs[$_]) $off" }) -join '  '
		$lines += ''
		if (-not $items.Count) { $lines += $dim + (Get-Text 'No versions' 'Версий нет') }
		$last = [Math]::Min($items.Count, $state.Top + $visible)
		for ($i = $state.Top; $i -lt $last; $i++) {
			$item = $items[$i]
			$package = Get-Package $item
			$status = Get-Status $item
			$size = if ($package) { '{0,4} {1}' -f [Math]::Round($package.Size / 1MB), (Get-Text 'MB' 'МБ') } else { ' ' * 7 }
			$name = $item.Version.PadRight(12)
			if ($i -eq $state.Cursor) {
				$lines += "$accent› ● $bold$name$off $($item.Date)  $size   $($status[0])$($status[1])"
			} else {
				$lines += "  ○ $name $dim$($item.Date)  $size$off   $($status[0])$($status[1])"
			}
		}
		$lines += ''
		$note = ''
		if ($items.Count) {
			$item = $items[$state.Cursor]
			if (-not ($item.Setup -or $item.Zip)) {
				$note = $yellow + (Get-Text 'No file for Windows, installation is unavailable' 'Файла для Windows нет, установка недоступна')
			} elseif (Test-Downgrade $item) {
				$note = Get-DowngradeText
			}
		}
		$lines += $note
		$lines += ''
		$lines += $dim + (Get-Text '↑↓ Select   ←→ Section   Enter Next   R Refresh   Q Quit' '↑↓ Выбор   ←→ Раздел   Enter Далее   R Обновить   Q Выход')
		Show-Frame $lines
	}

	function Select-Version {
		while ($true) {
			Show-Versions
			$items = @(Get-TabItems)
			switch (Read-MenuKey) {
				'UpArrow' { if ($state.Cursor -gt 0) { $state.Cursor-- } }
				'DownArrow' { if ($state.Cursor -lt $items.Count - 1) { $state.Cursor++ } }
				{ $_ -in 'LeftArrow', 'RightArrow', 'Tab' } { $state.Tab = 1 - $state.Tab; Reset-Cursor }
				'R' {
					Write-Text ("`r  $accent" + (Get-Text 'Refreshing...' 'Обновление...') + "$off$esc[K")
					Update-Versions
					Reset-Cursor
				}
				{ $_ -in 'Enter', 'Spacebar' } {
					if ($items.Count -and ($items[$state.Cursor].Setup -or $items[$state.Cursor].Zip)) { return $items[$state.Cursor] }
				}
				{ $_ -in 'Q', 'Escape' } { return $null }
			}
		}
	}

	# Components
	function Get-Options {
		@{ Key = 'Shortcut'; Name = (Get-Text 'Desktop shortcut' 'Ярлык на рабочем столе'); Note = '' }
		@{ Key = 'Tgws'; Name = 'TG WS Proxy'; Note = (Get-Text 'Connection via WebSocket' 'Подключение через WebSocket') }
		@{ Key = 'Ayu'; Name = (Get-Text 'AyuGram features' 'Функции AyuGram'); Note = (Get-Text 'Ghost mode and deleted messages' 'Режим призрака и удалённые сообщения') }
		@{ Key = 'Launch'; Name = (Get-Text 'Launch after installation' 'Запуск после установки'); Note = '' }
	}

	function Show-Components($Item, [int]$Focus) {
		$options = @(Get-Options)
		$lines = @(Get-Header 2)
		$kinds = @((Get-Text 'Installer' 'Обычная установка'), (Get-Text 'Portable' 'Портативная версия'))
		$mark = if ($Focus -eq 0) { "$accent›$off " } else { '  ' }
		$lines += $mark + ((0..1 | ForEach-Object { $(if ($_ -eq [int]$state.Portable) { $pill } else { $dim }) + " $($kinds[$_]) $off" }) -join '  ')
		$lines += ''
		for ($i = 0; $i -lt $options.Count; $i++) {
			$option = $options[$i]
			$toggle = if ($state[$option.Key]) { "$accent$bold──●$off" } else { "$dim○──$off" }
			$lines += if ($Focus -eq $i + 1) { "$accent›$off $toggle  $bold$($option.Name)" } else { "  $toggle  $($option.Name)" }
			if ($option.Note) { $lines += "       $dim$($option.Note)" }
		}
		$lines += ''
		$button = Get-Text "Install $($Item.Version)" "Установить $($Item.Version)"
		$lines += if ($Focus -gt $options.Count) { "$accent›$off $pill  $button  " } else { "    $dim$button" }
		$lines += ''
		$lines += $dim + (Get-Text 'Folder: ' 'Папка: ') + (Get-TargetDir)
		if (-not (Get-Package $Item)) {
			$lines += $yellow + (Get-Text 'This kind is not published for the selected version' 'Для выбранной версии этот вид не опубликован')
		}
		if (Test-Downgrade $Item) { $lines += Get-DowngradeText }
		if (Test-Running) {
			$lines += $yellow + '▲ ' + (Get-Text 'Running exDesktop will be closed' 'Запущенный exDesktop будет закрыт')
		}
		$lines += ''
		$lines += $dim + (Get-Text '↑↓ Select   Space Toggle   Enter Confirm   Esc Back' '↑↓ Выбор   Пробел Переключить   Enter Подтвердить   Esc Назад')
		Show-Frame $lines
	}

	function Select-Components($Item) {
		$options = @(Get-Options)
		$focus = $options.Count + 1
		if (-not (Get-Package $Item)) { $state.Portable = -not $state.Portable }
		Sync-Ayu
		while ($true) {
			Show-Components $Item $focus
			switch (Read-MenuKey) {
				'UpArrow' { if ($focus -gt 0) { $focus-- } }
				'DownArrow' { if ($focus -le $options.Count) { $focus++ } }
				'Q' { return 'quit' }
				'Escape' { return 'back' }
				{ $_ -in 'LeftArrow', 'RightArrow', 'Enter', 'Spacebar' } {
					if ($focus -eq 0) {
						$state.Portable = -not $state.Portable
						Sync-Ayu
					} elseif ($focus -le $options.Count) {
						$name = $options[$focus - 1].Key
						$state[$name] = -not $state[$name]
					} elseif ($_ -in 'Enter', 'Spacebar') {
						if (Get-Package $Item) { return 'install' }
					}
				}
			}
		}
	}

	# Progress
	function Write-Step([string]$Style, [string]$Mark, [string]$Text) {
		$clear = if ($ansi) { "`r$esc[K" } else { '' }
		Write-Text "$clear  $Style$Mark$off $Text`r`n"
	}

	function Start-Step([string]$Text) { if ($ansi) { Write-Text "  $accent○$off $Text" } }

	function Save-Package($Package, [string]$Path) {
		$title = Get-Text 'Download' 'Загрузка'
		Start-Step $title
		$total = [Math]::Round($Package.Size / 1MB)
		$unit = Get-Text 'MB' 'МБ'
		try {
			if ($ansi) { Write-Text "$esc[?25l" }
			$request = [Net.HttpWebRequest]::Create($Package.Url)
			$request.UserAgent = $agent
			$request.Timeout = 30000
			$request.ReadWriteTimeout = 60000
			$response = $request.GetResponse()
			$source = $response.GetResponseStream()
			$target = [IO.File]::Create($Path)
			$buffer = New-Object byte[] 262144
			$done = 0L
			$clock = [Diagnostics.Stopwatch]::StartNew()
			$shown = -1000
			while (($read = $source.Read($buffer, 0, $buffer.Length)) -gt 0) {
				$target.Write($buffer, 0, $read)
				$done += $read
				if ($ansi -and $clock.ElapsedMilliseconds - $shown -ge 100) {
					$shown = $clock.ElapsedMilliseconds
					$share = [Math]::Min(1.0, $done / [Math]::Max(1, $Package.Size))
					$filled = [int][Math]::Floor($share * 30)
					$bar = "$accent$('━' * $filled)$dim$('─' * (30 - $filled))$off"
					Write-Text ("`r  $accent○$off $title  $bar  {0,3}%  {1} / {2} {3}$esc[K" -f [int][Math]::Floor($share * 100), [Math]::Floor($done / 1MB), $total, $unit)
				}
			}
		} catch [Net.WebException], [IO.IOException], [Management.Automation.MethodInvocationException] {
			if ($ansi) { Write-Text "`r`n" }
			Stop-Install 'Download failed, check the connection' 'Загрузка не удалась, проверьте соединение'
		} finally {
			if ($target) { $target.Dispose() }
			if ($response) { $response.Dispose() }
			if ($ansi) { Write-Text "$esc[?25h" }
		}
		Write-Step $green '√' $title
	}

	function Test-Package($Package, [string]$Path) {
		$title = Get-Text 'Checksum' 'Контрольная сумма'
		Start-Step $title
		$stream = [IO.File]::OpenRead($Path)
		$sha = [Security.Cryptography.SHA256]::Create()
		try {
			$actual = -join ($sha.ComputeHash($stream) | ForEach-Object { $_.ToString('x2') })
		} finally {
			$stream.Dispose()
			$sha.Dispose()
		}
		if ($actual -ne $Package.Hash) {
			if ($ansi) { Write-Text "`r`n" }
			Stop-Install 'Checksum mismatch, the download is damaged or replaced' 'Контрольная сумма не совпадает, файл повреждён или подменён'
		}
		Write-Step $green '√' $title
	}

	# Files
	function Get-SetupArguments {
		$tasks = @(
			if ($state.Shortcut) { 'desktopicon' }
			if ($state.Tgws) { 'tgws' }
			if ($state.Ayu) { 'ayu' }
		) -join ','
		$arguments = "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /TASKS=`"$tasks`""
		if ($Dir) { $arguments += " /DIR=`"$(Get-TargetDir)`"" }
		$arguments
	}

	function Save-Ayu {
		$value = "ayu=$([int]$state.Ayu)`r`n"
		[IO.File]::WriteAllText((Join-Path (Get-TargetDir) 'exd_install.conf'), $value)
	}

	function Install-Setup([string]$Path) {
		$title = Get-Text 'Installation' 'Установка'
		Start-Step $title
		$process = Start-Process -FilePath $Path -ArgumentList (Get-SetupArguments) -PassThru
		$null = $process.Handle
		$process.WaitForExit()
		if ($process.ExitCode -ne 0) {
			if ($ansi) { Write-Text "`r`n" }
			Stop-Install "The installer finished with code $($process.ExitCode)" "Установщик завершился с кодом $($process.ExitCode)"
		}
		$stored = Get-StoredAyu
		if ($null -ne $stored -and $stored -ne $state.Ayu) { Save-Ayu }
		Write-Step $green '√' $title
	}

	function Install-Portable([string]$Path) {
		$title = Get-Text 'Files' 'Файлы'
		Start-Step $title
		Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
		$target = Get-TargetDir
		$root = [IO.Path]::GetFullPath($target) + '\'
		$null = [IO.Directory]::CreateDirectory($target)
		$archive = [IO.Compression.ZipFile]::OpenRead($Path)
		Get-ChildItem -Path (Join-Path $target 'python') -Filter *.py -File -ErrorAction SilentlyContinue | Remove-Item -Force -Confirm:$false
		try {
			foreach ($entry in $archive.Entries) {
				$name = $entry.FullName.Replace('/', '\')
				$file = [IO.Path]::GetFullPath((Join-Path $target $name))
				if (-not $file.StartsWith($root, [StringComparison]::OrdinalIgnoreCase)) {
					Stop-Install 'The archive is damaged' 'Архив повреждён'
				}
				if ($name.EndsWith('\')) {
					$null = [IO.Directory]::CreateDirectory($file)
					continue
				}
				if (-not $state.Tgws -and $name -like 'python\tgws\*') { continue }
				$null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
				[IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $file, $true)
			}
		} finally { $archive.Dispose() }
		$proxy = Join-Path $target 'python\tgws'
		if (-not $state.Tgws -and (Test-Path -LiteralPath $proxy)) { Remove-Item -LiteralPath $proxy -Recurse -Force -Confirm:$false }
		Save-Ayu
		Write-Step $green '√' $title
		if ($state.Shortcut) {
			$shell = New-Object -ComObject WScript.Shell
			$link = $shell.CreateShortcut((Join-Path ([Environment]::GetFolderPath('Desktop')) 'exDesktop.lnk'))
			$link.TargetPath = Join-Path $target 'Telegram.exe'
			$link.WorkingDirectory = $target
			$link.Save()
			Write-Step $green '√' (Get-Text 'Desktop shortcut' 'Ярлык на рабочем столе')
		}
	}

	# Main
	$encoding = [Console]::OutputEncoding
	$protocols = [Net.ServicePointManager]::SecurityProtocol
	$work = ''
	try {
		[Console]::OutputEncoding = New-Object Text.UTF8Encoding $false
		[Net.ServicePointManager]::SecurityProtocol = $protocols -bor [Net.SecurityProtocolType]::Tls12
		if (-not [Environment]::Is64BitOperatingSystem) {
			Stop-Install 'Only 64-bit Windows is supported' 'Поддерживается только 64-разрядная Windows'
		}
		$interactive = $ansi -and -not ($Yes -or $List -or $Version) -and -not [Console]::IsInputRedirected
		if ($ansi) { Write-Text ("`r`n  $dim" + (Get-Text 'Loading versions...' 'Получение списка версий...') + $off) }
		try { Update-Versions } finally { if ($ansi) { Write-Text "`r$esc[K" } }

		if ($List) {
			foreach ($entry in $state.Versions) {
				$status = Get-Status $entry
				$kind = if ($entry.Pre) { Get-Text 'pre-release' 'предварительная' } else { '' }
				Write-Text "  $($entry.Version.PadRight(12)) $($entry.Date)  $($status[0])$($status[1])$off  $kind`r`n"
			}
			return
		}

		$chosen = $null
		if ($interactive) {
			$state.Launch = $true
			Reset-Cursor
			Enter-Screen
			while ($true) {
				$chosen = Select-Version
				if (-not $chosen) { break }
				$answer = Select-Components $chosen
				if ($answer -eq 'install') { break }
				if ($answer -eq 'quit') { $chosen = $null; break }
			}
			Exit-Screen
			if (-not $chosen) {
				Write-Text ('  ' + (Get-Text 'Installation cancelled' 'Установка отменена') + "`r`n")
				return
			}
		} else {
			Sync-Ayu
			if ($Version) {
				$wanted = $Version -replace '^v'
				$chosen = $state.Versions | Where-Object { $_.Version -eq $wanted } | Select-Object -First 1
				if (-not $chosen) { Stop-Install "Version $wanted was not found" "Версия $wanted не найдена" }
			} else {
				$chosen = $state.Versions | Where-Object { ($Pre -or -not $_.Pre) -and (Get-Package $_) } | Select-Object -First 1
			}
			if (-not $chosen -or -not (Get-Package $chosen)) {
				Stop-Install 'The release file was not found' 'Файл релиза не найден'
			}
		}

		$package = Get-Package $chosen
		if (-not $package.Url.StartsWith($downloads)) { Stop-Install 'Unexpected download address' 'Неожиданный адрес загрузки' }
		if ($package.Hash -notmatch '^[0-9a-f]{64}$') { Stop-Install 'The release checksum was not found' 'Контрольная сумма релиза не найдена' }
		Assert-TargetDir
		$target = Get-TargetDir
		Write-Text "`r`n  $bold$accent"
		Write-Text "exDesktop $($chosen.Version)$off  $($dim)Windows x64$off`r`n`r`n"
		if (Test-Downgrade $chosen) { Write-Text "  $(Get-DowngradeText)$off`r`n" }
		if ($DryRun) {
			Write-Text "  $($package.Url)`r`n  $target`r`n"
			if ($state.Portable) {
				Write-Text "  shortcut=$([int]$state.Shortcut) tgws=$([int]$state.Tgws) ayu=$([int]$state.Ayu) launch=$([int]$state.Launch)`r`n"
			} else {
				Write-Text "  $(Get-SetupArguments) launch=$([int]$state.Launch)`r`n"
			}
			return
		}

		$work = Join-Path ([IO.Path]::GetTempPath()) ('exDesktop-' + [Guid]::NewGuid().ToString('N'))
		$null = [IO.Directory]::CreateDirectory($work)
		$file = Join-Path $work $(if ($state.Portable) { 'package.zip' } else { 'exDesktop-setup.exe' })
		Save-Package $package $file
		Test-Package $package $file
		if ($state.Portable) { Install-Portable $file } else { Install-Setup $file }

		Write-Text ("`r`n  $bold" + (Get-Text "exDesktop $($chosen.Version) is installed" "exDesktop $($chosen.Version) установлен") + "$off`r`n")
		Write-Text ("  $dim" + (Get-Text 'Folder: ' 'Папка: ') + "$target$off`r`n`r`n")
		if ($state.Launch) { Start-Process -FilePath (Join-Path $target 'Telegram.exe') -WorkingDirectory $target }
	} catch {
		Exit-Screen
		$message = if ($_.Exception.InnerException -and $_.Exception -is [Management.Automation.MethodInvocationException]) { $_.Exception.InnerException.Message } else { $_.Exception.Message }
		Write-Text "`r`n  $red×$off $message`r`n`r`n"
		if ($Yes -or $Version) { throw }
	} finally {
		Exit-Screen
		if ($work -and (Test-Path -LiteralPath $work)) { Remove-Item -LiteralPath $work -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue }
		[Net.ServicePointManager]::SecurityProtocol = $protocols
		try { [Console]::OutputEncoding = $encoding } catch { $null = $_ }
	}
}
