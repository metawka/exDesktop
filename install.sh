#!/bin/sh
set -eu

REPO="metawka/exDesktop"
API="https://api.github.com/repos/$REPO"
DOWNLOADS="https://github.com/$REPO/releases/download/"

ASSUME_YES=0
LIST_ONLY=0
DRY_RUN=0
WITH_PRE=0
WANT_VERSION=""
OPT_MENU=""
OPT_TGWS=""
OPT_AYU=""
OPT_LAUNCH=""
PREFIX=""
LANGUAGE_CODE=""
TMP=""
STAGE=""
BACKUP=""
TARGET=""
TTY_STATE=""
ALT_SCREEN=0
INTERACTIVE=0
COUNT=0
JOB=""

# Output
say() {
	if [ "$RU" = 1 ]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi
}

tr_() {
	if [ "$RU" = 1 ]; then TEXT="$2"; else TEXT="$1"; fi
}

short_path() {
	case "$1" in
		"$HOME"/*) SHORT="~${1#"$HOME"}" ;;
		*) SHORT="$1" ;;
	esac
}

fail() {
	leave_screen
	tr_ "Error: $1" "Ошибка: $2"
	printf '\n  %s%s%s %s\n\n' "$C_RED" "$G_FAIL" "$C_OFF" "$TEXT" >&2
	exit 1
}

usage() {
	say "Usage: install.sh [options]

  --version=VERSION       install the given version
  --pre                   include pre-releases when choosing the latest version
  --list                  show versions and build statuses
  --yes                   install without the menu
  --prefix=DIR            installation folder
  --menu, --no-menu       application menu entry (Linux)
  --tgws, --no-tgws       TG WS Proxy
  --ayu, --no-ayu         AyuGram features
  --launch, --no-launch   launch after installation
  --lang=ru|en            language
  --dry-run               show the choice without installing" \
"Использование: install.sh [параметры]

  --version=ВЕРСИЯ        установка указанной версии
  --pre                   учёт предварительных версий при выборе последней
  --list                  список версий и статусы сборок
  --yes                   установка без меню
  --prefix=ПАПКА          папка установки
  --menu, --no-menu       ярлык в меню приложений (Linux)
  --tgws, --no-tgws       TG WS Proxy
  --ayu, --no-ayu         функции AyuGram
  --launch, --no-launch   запуск после установки
  --lang=ru|en            язык
  --dry-run               показ выбора без установки"
}

setup_look() {
	case "$LANGUAGE_CODE" in
		ru) RU=1 ;;
		en) RU=0 ;;
		*)
			RU=0
			case "${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}" in
				ru*) RU=1 ;;
				*)
					if [ "$(uname -s)" = "Darwin" ]; then
						case "$(defaults read -g AppleLocale 2>/dev/null || true)" in
							ru*) RU=1 ;;
						esac
					fi ;;
			esac ;;
	esac
	ESC="$(printf '\033')"
	if [ -t 1 ] && [ -z "${NO_COLOR:-}" ] && [ "${TERM:-dumb}" != "dumb" ]; then
		C_OFF="$ESC[0m"
		C_BOLD="$ESC[1m"
		C_DIM="$ESC[38;5;244m"
		C_ACCENT="$ESC[38;5;69m"
		C_PILL="$ESC[48;5;69m$ESC[38;5;231m$ESC[1m"
		C_GREEN="$ESC[38;5;71m"
		C_YELLOW="$ESC[38;5;172m"
		C_RED="$ESC[38;5;167m"
	else
		C_OFF="" C_BOLD="" C_DIM="" C_ACCENT="" C_PILL="" C_GREEN="" C_YELLOW="" C_RED=""
	fi
	case "${LC_ALL:-${LC_CTYPE:-${LANG:-}}}" in
		*[Uu][Tt][Ff]*) UNICODE=1 ;;
		*) UNICODE="$RU" ;;
	esac
	if [ "$UNICODE" = 1 ]; then
		G_OK="✓" G_FAIL="×" G_CUR="›" G_ON="●" G_OFF="○" G_LINE="────"
		G_SW_ON="━━●" G_SW_OFF="●━━" G_FULL="━" G_EMPTY="─" G_UD="↑↓" G_LR="←→" G_WARN="▲"
	else
		G_OK="+" G_FAIL="x" G_CUR=">" G_ON="*" G_OFF="o" G_LINE="----"
		G_SW_ON="[x]" G_SW_OFF="[ ]" G_FULL="#" G_EMPTY="-" G_UD="Up/Down" G_LR="Left/Right" G_WARN="!"
	fi
}

# Screen
enter_screen() {
	TTY_STATE="$(stty -g <&3)"
	stty -icanon -echo min 1 time 0 <&3
	printf '\033[?1049h\033[?25l\033[2J'
	ALT_SCREEN=1
}

leave_screen() {
	if [ "$ALT_SCREEN" = 1 ]; then
		printf '\033[?25h\033[?1049l'
		ALT_SCREEN=0
	fi
	if [ -n "$TTY_STATE" ]; then
		stty "$TTY_STATE" <&3 2>/dev/null || true
		TTY_STATE=""
	fi
}

cleanup() {
	leave_screen
	[ -z "$JOB" ] || kill "$JOB" 2>/dev/null || true
	[ ! -t 1 ] || printf '\033[?25h'
	if [ -n "$BACKUP" ] && [ -e "$BACKUP" ]; then
		if [ -e "$TARGET" ]; then rm -rf "$BACKUP"; else mv "$BACKUP" "$TARGET"; fi
	fi
	[ -z "$STAGE" ] || rm -rf "$STAGE"
	[ -z "$TMP" ] || rm -rf "$TMP"
}

row() {
	FRAME="$FRAME  $1$C_OFF$ESC[K
"
}

flush_frame() {
	printf '\033[H%s\033[J' "$FRAME"
}

read_keys() {
	KEYS=""
	BYTES="$(dd bs=32 count=1 2>/dev/null <&3 | od -An -tu1 | tr '\n' ' ')"
	set -- $BYTES
	[ $# -gt 0 ] || KEYS="quit"
	while [ $# -gt 0 ]; do
		if [ "$1" = 27 ] && [ $# -ge 3 ] && { [ "$2" = 91 ] || [ "$2" = 79 ]; }; then
			case "$3" in
				65) KEYS="$KEYS up" ;;
				66) KEYS="$KEYS down" ;;
				67) KEYS="$KEYS right" ;;
				68) KEYS="$KEYS left" ;;
			esac
			shift 3
			continue
		fi
		case "$1" in
			27) KEYS="$KEYS back" ;;
			10|13) KEYS="$KEYS enter" ;;
			32) KEYS="$KEYS space" ;;
			9) KEYS="$KEYS tab" ;;
			107) KEYS="$KEYS up" ;;
			106) KEYS="$KEYS down" ;;
			113|81|4) KEYS="$KEYS quit" ;;
			114|82) KEYS="$KEYS refresh" ;;
			208|209)
				case "$1 ${2:-}" in
					"208 185"|"208 153") KEYS="$KEYS quit" ;;
					"208 186"|"208 154") KEYS="$KEYS refresh" ;;
				esac
				[ $# -lt 2 ] || shift ;;
		esac
		shift
	done
}

header() {
	FRAME="
"
	row "$C_BOLD$C_ACCENT""exDesktop"
	tr_ "Installation for $PLATFORM_NAME" "Установка для $PLATFORM_NAME"
	row "$C_DIM$TEXT"
	row ""
	if [ "$1" = 1 ]; then
		tr_ "Version" "Версия"
		STEPS="$C_ACCENT$G_ON $C_BOLD$TEXT$C_OFF $C_DIM$G_LINE"
		tr_ "Components" "Компоненты"
		STEPS="$STEPS $G_OFF $TEXT"
	else
		tr_ "Version" "Версия"
		STEPS="$C_GREEN$G_OK$C_OFF $TEXT $C_ACCENT$G_LINE"
		tr_ "Components" "Компоненты"
		STEPS="$STEPS $G_ON $C_BOLD$TEXT$C_OFF$C_DIM"
	fi
	tr_ "Installation" "Установка"
	row "$STEPS $G_LINE $G_OFF $TEXT"
	row ""
}

# Network
fetch() {
	if command -v curl >/dev/null 2>&1; then
		curl -fsSL --retry 2 --connect-timeout 20 "$1" -o "$2" 2>/dev/null </dev/null
	else
		wget -qO "$2" "$1" 2>/dev/null </dev/null
	fi
}

tokens() {
	tr -d '\r' < "$1" | LC_ALL=C grep -oE '"([^"\\]|\\.)*"|[][{}:,]|[^][{}:,"[:space:]]+' || true
}

JSON_WALK='
	function text(v) { if (v ~ /^"/) v = substr(v, 2, length(v) - 2); return v }
	$0 == "{" { d++; kind[d] = "{"; wait = 1; opened(); next }
	$0 == "[" { d++; kind[d] = "["; wait = 0; next }
	$0 == "}" || $0 == "]" { if ($0 == "}") closed(); d--; wait = 0; next }
	$0 == ":" { wait = 0; next }
	$0 == "," { wait = (kind[d] == "{"); next }
	wait { key[d] = text($0); next }
	{ scalar(key[d], text($0)) }
'

load_versions() {
	fetch "$API/releases?per_page=30" "$TMP/releases.json" || return 1
	RUNS_KNOWN=1
	fetch "$API/actions/workflows/$WORKFLOW/runs?per_page=20" "$TMP/runs.json" || RUNS_KNOWN=0
	if [ "$RUNS_KNOWN" = 1 ]; then
		tokens "$TMP/runs.json" | LC_ALL=C awk '
			function opened() { if (d == 3) { branch = title = status = result = started = "" } }
			function closed() {
				if (d == 3 && key[1] == "workflow_runs") {
					gsub(/[^A-Za-z0-9._ -]/, "", title)
					print "RUN|" branch "|" status "|" result "|" started "|" title
				}
			}
			function scalar(k, v) {
				if (d != 3) return
				if (k == "head_branch") branch = v
				else if (k == "display_title") title = v
				else if (k == "status") status = v
				else if (k == "conclusion") result = v
				else if (k == "run_started_at") started = v
			}
		'"$JSON_WALK" > "$TMP/runs.txt"
	else
		: > "$TMP/runs.txt"
	fi
	tokens "$TMP/releases.json" | LC_ALL=C awk -v head="$ASSET_HEAD" -v tail="$ASSET_TAIL" '
		function opened() {
			if (d == 2) { tag = pre = draft = date = url = sha = ""; size = 0 }
			if (d == 4) { name = link = digest = state = ""; bytes = 0 }
		}
		function closed() {
			if (d == 4 && key[2] == "assets" && state == "uploaded" && index(name, head) == 1 \
				&& substr(name, length(name) - length(tail) + 1) == tail) {
				url = link; size = bytes; sha = digest
				sub(/^sha256:/, "", sha)
			}
			if (d == 2 && draft != "true" && tag ~ /^[A-Za-z0-9._-]+$/)
				print "REL|" tag "|" pre "|" substr(date, 1, 10) "|" size "|" sha "|" url
		}
		function scalar(k, v) {
			if (d == 2) {
				if (k == "tag_name") tag = v
				else if (k == "prerelease") pre = v
				else if (k == "draft") draft = v
				else if (k == "published_at") date = v
			} else if (d == 4) {
				if (k == "name") name = v
				else if (k == "browser_download_url") link = v
				else if (k == "digest") digest = v
				else if (k == "state") state = v
				else if (k == "size") bytes = v
			}
		}
	'"$JSON_WALK" > "$TMP/releases.txt"
	[ -s "$TMP/releases.txt" ] || return 1
	LC_ALL=C awk -F'|' -v now="$(date -u +%s)" -v known="$RUNS_KNOWN" '
		function epoch(s, y, m, dd, era, yoe, doy) {
			y = substr(s, 1, 4) + 0; m = substr(s, 6, 2) + 0; dd = substr(s, 9, 2) + 0
			if (m <= 2) { y--; m += 12 }
			era = int(y / 400); yoe = y - era * 400
			doy = int((153 * (m - 3) + 2) / 5) + dd - 1
			return (era * 146097 + yoe * 365 + int(yoe / 4) - int(yoe / 100) + doy - 719468) * 86400 \
				+ substr(s, 12, 2) * 3600 + substr(s, 15, 2) * 60 + substr(s, 18, 2)
		}
		$1 == "RUN" { n++; branch[n] = $2; status[n] = $3; result[n] = $4; started[n] = $5; title[n] = $6; next }
		{
			state = known ? "none" : "unknown"; minutes = 0
			if ($7 != "") state = "ready"
			else for (i = 1; i <= n; i++) {
				if (branch[i] != $2 && index(" " title[i] " ", " " $2 " ") == 0) continue
				if (status[i] == "in_progress") {
					state = "building"
					minutes = int((now - epoch(started[i])) / 60)
					if (minutes < 0) minutes = 0
				} else if (status[i] != "completed") state = "queued"
				else if (result[i] == "cancelled") state = "cancelled"
				else if (result[i] != "success") state = "failed"
				break
			}
			version = $2; sub(/^v/, "", version)
			date = substr($4, 9, 2) "." substr($4, 6, 2) "." substr($4, 1, 4)
			print version "|" ($3 == "true") "|" date "|" int($5 / 1048576 + 0.5) "|" $5 "|" state "|" minutes "|" $6 "|" $7
		}
	' "$TMP/runs.txt" "$TMP/releases.txt" > "$TMP/versions.txt"
	COUNT=0
	while IFS='|' read -r f_ver f_pre f_date f_mb f_size f_state f_min f_sha f_url; do
		COUNT=$((COUNT + 1))
		eval "VER_$COUNT=\$f_ver PRE_$COUNT=\$f_pre DATE_$COUNT=\$f_date MB_$COUNT=\$f_mb SIZE_$COUNT=\$f_size"
		eval "STATE_$COUNT=\$f_state MIN_$COUNT=\$f_min SHA_$COUNT=\$f_sha URL_$COUNT=\$f_url"
	done < "$TMP/versions.txt"
}

select_item() {
	eval "VERSION=\$VER_$1 IS_PRE=\$PRE_$1 DATE=\$DATE_$1 MB=\$MB_$1 SIZE=\$SIZE_$1"
	eval "STATE=\$STATE_$1 MINUTES=\$MIN_$1 DIGEST=\$SHA_$1 URL=\$URL_$1"
}

state_text() {
	case "$STATE" in
		ready)
			STATE_COLOR="$C_GREEN"
			tr_ "Available" "Доступна"
			if [ "$VERSION" = "$INSTALLED" ]; then
				STATE_COLOR="$C_ACCENT"
				tr_ "Installed" "Установлена"
			fi ;;
		building)
			STATE_COLOR="$C_YELLOW"
			if [ "$MINUTES" -ge 60 ]; then
				tr_ "Building, $((MINUTES / 60)) h $((MINUTES % 60)) min" "Сборка, $((MINUTES / 60)) ч $((MINUTES % 60)) мин"
			else
				tr_ "Building, $MINUTES min" "Сборка, $MINUTES мин"
			fi ;;
		queued) STATE_COLOR="$C_YELLOW"; tr_ "Build queued" "Сборка в очереди" ;;
		failed) STATE_COLOR="$C_RED"; tr_ "Build failed" "Ошибка сборки" ;;
		cancelled) STATE_COLOR="$C_RED"; tr_ "Build cancelled" "Сборка отменена" ;;
		unknown) STATE_COLOR="$C_DIM"; tr_ "Status unavailable" "Статус недоступен" ;;
		*) STATE_COLOR="$C_DIM"; tr_ "No file" "Нет файла" ;;
	esac
	STATE_LABEL="$TEXT"
}

latest_ready() {
	FOUND=0
	i=1
	while [ "$i" -le "$COUNT" ]; do
		select_item "$i"
		if [ "$STATE" = ready ] && { [ "$IS_PRE" = 0 ] || [ "$1" = 1 ]; }; then
			FOUND="$i"
			return
		fi
		i=$((i + 1))
	done
}

print_list() {
	i=1
	while [ "$i" -le "$COUNT" ]; do
		select_item "$i"
		state_text
		if [ "$IS_PRE" = 1 ]; then tr_ "pre-release" "предварительная"; else TEXT=""; fi
		printf '  %-12s %s  %s%s%s  %s\n' "$VERSION" "$DATE" "$STATE_COLOR" "$STATE_LABEL" "$C_OFF" "$TEXT"
		i=$((i + 1))
	done
}

# Data
read_data_version() {
	DATA_VERSION=0
	if [ -r "$DATA_DIR/tdata/key_datas" ]; then
		DATA_VERSION="$(od -An -tu1 -j4 -N4 "$DATA_DIR/tdata/key_datas" 2>/dev/null \
			| awk 'NF == 4 { print $1 + $2 * 256 + $3 * 65536 + $4 * 16777216 }')"
		[ -n "$DATA_VERSION" ] || DATA_VERSION=0
	fi
}

is_downgrade() {
	[ "$DATA_VERSION" -gt "$(printf '%s\n' "$VERSION" | awk -F. '{ print $1 * 1000000 + $2 * 1000 + $3 }')" ]
}

conf_value() {
	[ ! -r "$DATA_DIR/exd_install.conf" ] || sed -n "s/^$1=\([01]\).*/\1/p" "$DATA_DIR/exd_install.conf" | head -n 1
}

default_option() {
	stored="$(conf_value "$1")"
	TEXT="${stored:-$2}"
}

# Versions
build_tab() {
	TAB_COUNT=0
	i=1
	while [ "$i" -le "$COUNT" ]; do
		eval "item_pre=\$PRE_$i"
		if [ "$item_pre" = "$TAB" ]; then
			TAB_COUNT=$((TAB_COUNT + 1))
			eval "TAB_$TAB_COUNT=\$i"
		fi
		i=$((i + 1))
	done
	CURSOR=1
	i=1
	while [ "$i" -le "$TAB_COUNT" ]; do
		eval "item=\$TAB_$i"
		eval "item_state=\$STATE_$item"
		if [ "$item_state" = ready ]; then
			CURSOR="$i"
			break
		fi
		i=$((i + 1))
	done
	TOP=1
}

draw_versions() {
	ROWS="$(stty size <&3 2>/dev/null | cut -d ' ' -f 1)"
	[ "${ROWS:-0}" -gt 0 ] || ROWS=24
	VISIBLE=$((ROWS - 16))
	[ "$VISIBLE" -ge 3 ] || VISIBLE=3
	[ "$VISIBLE" -le 10 ] || VISIBLE=10
	[ "$CURSOR" -ge "$TOP" ] || TOP="$CURSOR"
	[ "$CURSOR" -lt $((TOP + VISIBLE)) ] || TOP=$((CURSOR - VISIBLE + 1))
	header 1
	tr_ "Stable" "Стабильные"
	if [ "$TAB" = 0 ]; then LINE="$C_PILL $TEXT $C_OFF"; else LINE="$C_DIM $TEXT $C_OFF"; fi
	tr_ "Pre-releases" "Предварительные"
	if [ "$TAB" = 1 ]; then LINE="$LINE  $C_PILL $TEXT $C_OFF"; else LINE="$LINE  $C_DIM $TEXT $C_OFF"; fi
	row "$LINE"
	row ""
	if [ "$TAB_COUNT" = 0 ]; then
		tr_ "No versions" "Версий нет"
		row "$C_DIM$TEXT"
	fi
	i="$TOP"
	while [ "$i" -le "$TAB_COUNT" ] && [ "$i" -lt $((TOP + VISIBLE)) ]; do
		eval "item=\$TAB_$i"
		select_item "$item"
		state_text
		tr_ "MB" "МБ"
		if [ "$MB" -gt 0 ]; then SIZE_TEXT="$(printf '%4s %s' "$MB" "$TEXT")"; else SIZE_TEXT="       "; fi
		NAME="$(printf '%-12s' "$VERSION")"
		if [ "$i" = "$CURSOR" ]; then
			row "$C_ACCENT$G_CUR $G_ON $C_BOLD$NAME$C_OFF $DATE  $SIZE_TEXT   $STATE_COLOR$STATE_LABEL"
		elif [ "$STATE" = ready ]; then
			row "  $G_OFF $NAME $C_DIM$DATE  $SIZE_TEXT$C_OFF   $STATE_COLOR$STATE_LABEL"
		else
			row "$C_DIM  $G_OFF $NAME $DATE  $SIZE_TEXT$C_OFF   $STATE_COLOR$STATE_LABEL"
		fi
		i=$((i + 1))
	done
	row ""
	NOTE=""
	if [ "$TAB_COUNT" -gt 0 ]; then
		eval "item=\$TAB_$CURSOR"
		select_item "$item"
		if [ "$STATE" != ready ]; then
			tr_ "No file for $PLATFORM_NAME yet, installation is unavailable" "Файла для $PLATFORM_NAME пока нет, установка недоступна"
			NOTE="$C_YELLOW$TEXT"
		elif is_downgrade; then
			tr_ "Older than the saved data, a new login will be required" "Старше сохранённых данных, потребуется повторный вход"
			NOTE="$C_YELLOW$G_WARN $TEXT"
		fi
	fi
	row "$NOTE"
	row ""
	tr_ "$G_UD Select   $G_LR Section   Enter Next   R Refresh   Q Quit" "$G_UD Выбор   $G_LR Раздел   Enter Далее   R Обновить   Q Выход"
	row "$C_DIM$TEXT"
	flush_frame
}

choose_version() {
	while :; do
		draw_versions
		read_keys
		for pressed in $KEYS; do
			case "$pressed" in
				up) [ "$CURSOR" -le 1 ] || CURSOR=$((CURSOR - 1)) ;;
				down) [ "$CURSOR" -ge "$TAB_COUNT" ] || CURSOR=$((CURSOR + 1)) ;;
				left|right|tab) TAB=$((1 - TAB)); build_tab ;;
				refresh)
					tr_ "Refreshing..." "Обновление..."
					printf '\r  %s%s%s\033[K' "$C_ACCENT" "$TEXT" "$C_OFF"
					if load_versions; then build_tab; fi ;;
				enter|space)
					if [ "$TAB_COUNT" -gt 0 ]; then
						eval "PICKED=\$TAB_$CURSOR"
						select_item "$PICKED"
						[ "$STATE" != ready ] || return 0
					fi ;;
				back|quit) return 1 ;;
			esac
		done
	done
}

# Components
add_option() {
	OPTION_COUNT=$((OPTION_COUNT + 1))
	tr_ "$2" "$3"
	eval "OPTION_KEY_$OPTION_COUNT=\$1 OPTION_NAME_$OPTION_COUNT=\$TEXT"
	tr_ "$4" "$5"
	eval "OPTION_NOTE_$OPTION_COUNT=\$TEXT"
}

build_options() {
	OPTION_COUNT=0
	if [ "$OS" = "Linux" ]; then
		add_option OPT_MENU "Application menu" "Меню приложений" \
			"Shortcut, tg:// links and .plugin files" "Ярлык, ссылки tg:// и файлы .plugin"
	fi
	add_option OPT_TGWS "TG WS Proxy" "TG WS Proxy" \
		"Connection via WebSocket, requires python3" "Подключение через WebSocket, требуется python3"
	add_option OPT_AYU "AyuGram features" "Функции AyuGram" \
		"Ghost mode and deleted messages" "Режим призрака и удалённые сообщения"
	add_option OPT_LAUNCH "Launch after installation" "Запуск после установки" "" ""
	FOCUS=$((OPTION_COUNT + 1))
}

draw_components() {
	header 2
	i=1
	while [ "$i" -le "$OPTION_COUNT" ]; do
		eval "option_key=\$OPTION_KEY_$i option_name=\$OPTION_NAME_$i option_note=\$OPTION_NOTE_$i"
		eval "option_value=\$$option_key"
		if [ "$option_value" = 1 ]; then SWITCH="$C_ACCENT$C_BOLD$G_SW_ON$C_OFF"; else SWITCH="$C_DIM$G_SW_OFF$C_OFF"; fi
		if [ "$i" = "$FOCUS" ]; then
			row "$C_ACCENT$G_CUR$C_OFF $SWITCH  $C_BOLD$option_name"
		else
			row "  $SWITCH  $option_name"
		fi
		[ -z "$option_note" ] || row "       $C_DIM$option_note"
		i=$((i + 1))
	done
	row ""
	tr_ "Install $VERSION" "Установить $VERSION"
	if [ "$FOCUS" -gt "$OPTION_COUNT" ]; then
		row "$C_ACCENT$G_CUR$C_OFF $C_PILL  $TEXT  "
	else
		row "    $C_DIM$TEXT"
	fi
	row ""
	short_path "$PREFIX"
	tr_ "Folder: $SHORT" "Папка: $SHORT"
	row "$C_DIM$TEXT"
	if is_downgrade; then
		tr_ "Older than the saved data, a new login will be required" "Старше сохранённых данных, потребуется повторный вход"
		row "$C_YELLOW$G_WARN $TEXT"
	fi
	row ""
	tr_ "$G_UD Select   Space Toggle   Enter Confirm   Esc Back" "$G_UD Выбор   Пробел Переключить   Enter Подтвердить   Esc Назад"
	row "$C_DIM$TEXT"
	flush_frame
}

choose_components() {
	build_options
	while :; do
		draw_components
		read_keys
		for pressed in $KEYS; do
			case "$pressed" in
				up) [ "$FOCUS" -le 1 ] || FOCUS=$((FOCUS - 1)) ;;
				down) [ "$FOCUS" -gt "$OPTION_COUNT" ] || FOCUS=$((FOCUS + 1)) ;;
				left|back) return 1 ;;
				quit) return 2 ;;
				enter|space)
					if [ "$FOCUS" -le "$OPTION_COUNT" ]; then
						eval "option_key=\$OPTION_KEY_$FOCUS"
						eval "$option_key=\$((1 - $option_key))"
					else
						return 0
					fi ;;
			esac
		done
	done
}

run_menu() {
	TAB="$WITH_PRE"
	build_tab
	enter_screen
	while :; do
		if ! choose_version; then
			leave_screen
			say "Installation cancelled" "Установка отменена"
			exit 0
		fi
		answer=0
		choose_components || answer=$?
		case "$answer" in
			0) break ;;
			2)
				leave_screen
				say "Installation cancelled" "Установка отменена"
				exit 0 ;;
		esac
	done
	leave_screen
}

# Progress
step_start() {
	tr_ "$1" "$2"
	STEP_TEXT="$TEXT"
	[ ! -t 1 ] || printf '  %s%s%s %s' "$C_ACCENT" "$G_OFF" "$C_OFF" "$STEP_TEXT"
}

step_done() {
	[ ! -t 1 ] || printf '\r\033[K'
	printf '  %s%s%s %s\n' "$C_GREEN" "$G_OK" "$C_OFF" "$STEP_TEXT"
}

step_warn() {
	[ ! -t 1 ] || printf '\r\033[K'
	tr_ "$1" "$2"
	printf '  %s%s%s %s\n' "$C_YELLOW" "$G_WARN" "$C_OFF" "$TEXT"
}

draw_bar() {
	have="$(wc -c < "$FILE" 2>/dev/null | tr -d ' ' || true)"
	percent=$(( ${have:-0} / (SIZE / 100 + 1) ))
	[ "$percent" -le 100 ] || percent=100
	filled=$((percent * 30 / 100))
	bar=""
	rest=""
	i=0
	while [ "$i" -lt 30 ]; do
		if [ "$i" -lt "$filled" ]; then bar="$bar$G_FULL"; else rest="$rest$G_EMPTY"; fi
		i=$((i + 1))
	done
	tr_ "MB" "МБ"
	printf '\r  %s%s%s %s  %s%s%s%s%s  %3s%%  %s / %s %s\033[K' "$C_ACCENT" "$G_OFF" "$C_OFF" "$STEP_TEXT" \
		"$C_ACCENT" "$bar" "$C_DIM" "$rest" "$C_OFF" "$percent" "$(( ${have:-0} / 1048576 ))" "$MB" "$TEXT"
}

download() {
	FILE="$TMP/package"
	: > "$FILE"
	step_start "Download" "Загрузка"
	if [ -t 1 ]; then
		printf '\033[?25l'
		fetch "$URL" "$FILE" &
		JOB=$!
		while kill -0 "$JOB" 2>/dev/null; do
			draw_bar
			sleep 0.2 2>/dev/null || sleep 1
		done
		result=0
		wait "$JOB" || result=$?
		JOB=""
		printf '\033[?25h'
	else
		result=0
		fetch "$URL" "$FILE" || result=$?
	fi
	if [ "$result" != 0 ]; then
		[ ! -t 1 ] || printf '\n'
		fail "download failed, check the connection" "загрузка не удалась, проверьте соединение"
	fi
	step_done
}

verify() {
	step_start "Checksum" "Контрольная сумма"
	if command -v sha256sum >/dev/null 2>&1; then
		ACTUAL="$(sha256sum < "$FILE" | cut -d ' ' -f 1)"
	else
		ACTUAL="$(shasum -a 256 < "$FILE" | cut -d ' ' -f 1)"
	fi
	[ "$ACTUAL" = "$DIGEST" ] || fail "checksum mismatch, the download is damaged or replaced" "контрольная сумма не совпадает, файл повреждён или подменён"
	step_done
}

# Files
swap_in() {
	if [ -e "$TARGET" ]; then
		BACKUP="$TARGET.old.$$"
		mv "$TARGET" "$BACKUP"
	fi
	mv "$1" "$TARGET"
	[ -z "$BACKUP" ] || rm -rf "$BACKUP"
	BACKUP=""
}

install_linux() {
	step_start "Files" "Файлы"
	TARGET="$PREFIX"
	mkdir -p "$(dirname "$PREFIX")"
	STAGE="$PREFIX.new.$$"
	mkdir "$STAGE"
	tar -xzf "$FILE" -C "$STAGE" || fail "archive is damaged" "архив повреждён"
	[ -x "$STAGE/exDesktop/exDesktop" ] || fail "archive is damaged" "архив повреждён"
	swap_in "$STAGE/exDesktop"
	mkdir -p "$HOME/.local/bin"
	rm -f "$HOME/.local/bin/exdesktop"
	printf '#!/bin/sh\nexec "%s/exDesktop" "$@"\n' "$PREFIX" > "$HOME/.local/bin/exdesktop"
	chmod +x "$HOME/.local/bin/exdesktop"
	TGWS_LIB="$PREFIX/python/tgws/lib"
	step_done
	[ "$OPT_MENU" = 1 ] || return 0
	step_start "Application menu" "Меню приложений"
	SHARE="${XDG_DATA_HOME:-$HOME/.local/share}"
	APPS="$SHARE/applications"
	ICONS="$SHARE/icons/hicolor/256x256/apps"
	MIME="$SHARE/mime/packages"
	mkdir -p "$APPS" "$ICONS" "$MIME"
	[ ! -f "$PREFIX/exDesktop.png" ] || cp "$PREFIX/exDesktop.png" "$ICONS/exdesktop.png"
	cat > "$APPS/exdesktop.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=exDesktop
Comment=Telegram client
Exec="$PREFIX/exDesktop" -- %u
Icon=exdesktop
Terminal=false
Categories=Network;InstantMessaging;Chat;
MimeType=x-scheme-handler/tg;application/x-exdesktop-plugin;
StartupWMClass=exDesktop
EOF
	cat > "$MIME/exdesktop-plugin.xml" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-exdesktop-plugin">
    <comment>exDesktop plugin</comment>
    <glob pattern="*.plugin"/>
  </mime-type>
</mime-info>
EOF
	if command -v update-mime-database >/dev/null 2>&1; then
		update-mime-database "$SHARE/mime" >/dev/null 2>&1 || true
	fi
	if command -v update-desktop-database >/dev/null 2>&1; then
		update-desktop-database "$APPS" >/dev/null 2>&1 || true
	fi
	step_done
}

install_macos() {
	step_start "Files" "Файлы"
	command -v ditto >/dev/null 2>&1 || fail "ditto is required" "нужна утилита ditto"
	mkdir -p "$PREFIX"
	TARGET="$PREFIX/exDesktop.app"
	STAGE="$PREFIX/.exDesktop.new.$$"
	mkdir "$STAGE"
	ditto -x -k "$FILE" "$STAGE" || fail "archive is damaged" "архив повреждён"
	[ -d "$STAGE/exDesktop.app" ] || fail "archive is damaged" "архив повреждён"
	xattr -dr com.apple.quarantine "$STAGE/exDesktop.app" 2>/dev/null || true
	swap_in "$STAGE/exDesktop.app"
	TGWS_LIB="$DATA_DIR/tgws-lib"
	step_done
}

install_tgws() {
	step_start "TG WS Proxy" "TG WS Proxy"
	if ! command -v python3 >/dev/null 2>&1; then
		step_warn "TG WS Proxy: python3 was not found, dependencies were skipped" "TG WS Proxy: python3 не найден, зависимости пропущены"
		return 0
	fi
	mkdir -p "$TGWS_LIB"
	if python3 -m pip install --quiet --disable-pip-version-check --upgrade --target "$TGWS_LIB" \
		cryptography==44.0.0 h2==4.1.0 httpx==0.28.1 certifi==2024.12.14 >"$TMP/pip.log" 2>&1 </dev/null; then
		step_done
	else
		step_warn "TG WS Proxy: dependencies were not installed, pip is required" "TG WS Proxy: зависимости не установлены, нужен pip"
	fi
}

is_running() {
	command -v pgrep >/dev/null 2>&1 || return 1
	if [ "$OS" = "Linux" ]; then
		pgrep -f "^$PREFIX/exDesktop-bin" >/dev/null 2>&1
	else
		pgrep -f "^$PREFIX/exDesktop.app/Contents/MacOS/" >/dev/null 2>&1
	fi
}

launch() {
	if [ "$OS" = "Linux" ]; then
		[ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] || return 0
		nohup "$PREFIX/exDesktop" >/dev/null 2>&1 </dev/null &
	else
		open "$TARGET" || true
	fi
}

# System
detect_system() {
	OS="$(uname -s)"
	ARCH="$(uname -m)"
	case "$OS" in
		Linux)
			[ "$ARCH" = "x86_64" ] || fail "only x86_64 builds are published for Linux" "для Linux публикуются только сборки x86_64"
			PLATFORM_NAME="Linux x64"
			WORKFLOW="linux-build.yml"
			ASSET_HEAD="exDesktop-linux-x64."
			ASSET_TAIL=".tar.gz"
			DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/exDesktop"
			[ -n "$PREFIX" ] || PREFIX="$HOME/.local/share/exDesktop/app"
			;;
		Darwin)
			WORKFLOW="macos-build.yml"
			ASSET_TAIL=".zip"
			if [ "$ARCH" = "arm64" ] || [ "$(sysctl -n hw.optional.arm64 2>/dev/null || true)" = "1" ]; then
				PLATFORM_NAME="macOS Apple Silicon"
				ASSET_HEAD="exDesktop-macos-arm64."
			else
				PLATFORM_NAME="macOS Intel"
				ASSET_HEAD="exDesktop-macos-x64."
			fi
			DATA_DIR="$HOME/Library/Application Support/exDesktop"
			if [ -z "$PREFIX" ]; then
				PREFIX="/Applications"
				[ -w "$PREFIX" ] || PREFIX="$HOME/Applications"
			fi
			;;
		*)
			fail "unsupported system $OS, use install.ps1 on Windows" "система $OS не поддерживается, для Windows предназначен install.ps1"
			;;
	esac
	case "$PREFIX" in
		/*) ;;
		*) PREFIX="$(pwd)/$PREFIX" ;;
	esac
	PREFIX="${PREFIX%/}"
	if [ "$OS" = "Linux" ] && [ -e "$PREFIX" ] && [ ! -e "$PREFIX/exDesktop-bin" ] \
		&& { [ ! -d "$PREFIX" ] || [ -n "$(ls -A "$PREFIX")" ]; }; then
		fail "$PREFIX contains other files, choose another folder" "в папке $PREFIX есть другие файлы, выберите другую папку"
	fi
	INSTALLED=""
	if [ -e "$PREFIX/exDesktop-bin" ] || [ -d "$PREFIX/exDesktop.app" ]; then
		[ ! -r "$DATA_DIR/exd_version" ] || INSTALLED="$(head -n 1 "$DATA_DIR/exd_version")"
	fi
	command -v curl >/dev/null 2>&1 || command -v wget >/dev/null 2>&1 || fail "curl or wget is required" "нужен curl или wget"
}

pick_automatically() {
	if [ -n "$WANT_VERSION" ]; then
		i=1
		while [ "$i" -le "$COUNT" ]; do
			select_item "$i"
			if [ "$VERSION" = "${WANT_VERSION#v}" ]; then
				state_text
				[ "$STATE" = ready ] || fail "$VERSION for $PLATFORM_NAME: $STATE_LABEL" "$VERSION для $PLATFORM_NAME: $STATE_LABEL"
				return 0
			fi
			i=$((i + 1))
		done
		fail "version $WANT_VERSION was not found" "версия $WANT_VERSION не найдена"
	fi
	latest_ready "$WITH_PRE"
	[ "$FOUND" != 0 ] || fail "release file for this system was not found" "файл релиза для этой системы не найден"
}

parse_arguments() {
	for arg in "$@"; do
		case "$arg" in
			-y|--yes) ASSUME_YES=1 ;;
			--version=*) WANT_VERSION="${arg#--version=}" ;;
			--pre) WITH_PRE=1 ;;
			--list) LIST_ONLY=1 ;;
			--dry-run) DRY_RUN=1 ;;
			--menu) OPT_MENU=1 ;;
			--no-menu) OPT_MENU=0 ;;
			--tgws) OPT_TGWS=1 ;;
			--no-tgws) OPT_TGWS=0 ;;
			--ayu) OPT_AYU=1 ;;
			--no-ayu) OPT_AYU=0 ;;
			--launch) OPT_LAUNCH=1 ;;
			--no-launch) OPT_LAUNCH=0 ;;
			--prefix=*) PREFIX="${arg#--prefix=}" ;;
			--lang=*) LANGUAGE_CODE="${arg#--lang=}" ;;
			-h|--help) SHOW_HELP=1 ;;
			*) BAD_ARGUMENT="$arg" ;;
		esac
	done
}

# Main
main() {
	SHOW_HELP=0
	BAD_ARGUMENT=""
	parse_arguments "$@"
	setup_look
	if [ "$SHOW_HELP" = 1 ]; then usage; exit 0; fi
	[ -z "$BAD_ARGUMENT" ] || fail "unknown option $BAD_ARGUMENT" "неизвестный параметр $BAD_ARGUMENT"
	detect_system
	trap cleanup EXIT
	trap '[ ! -t 1 ] || echo; exit 130' INT
	trap 'exit 143' TERM HUP
	TMP="$(mktemp -d)"
	read_data_version

	if [ "$ASSUME_YES" = 0 ] && [ "$LIST_ONLY" = 0 ] && [ -z "$WANT_VERSION" ] && [ -t 1 ] \
		&& [ "${TERM:-dumb}" != "dumb" ] && (exec 3</dev/tty) 2>/dev/null; then
		exec 3</dev/tty
		INTERACTIVE=1
	fi

	[ -n "$OPT_MENU" ] || OPT_MENU=1
	if [ -z "$OPT_TGWS" ]; then default_option tgws 1; OPT_TGWS="$TEXT"; fi
	if [ -z "$OPT_AYU" ]; then default_option ayu 0; OPT_AYU="$TEXT"; fi
	[ -n "$OPT_LAUNCH" ] || OPT_LAUNCH="$INTERACTIVE"

	if [ -t 1 ]; then
		tr_ "Loading versions and build statuses..." "Получение версий и статусов сборок..."
		printf '\n  %s%s%s' "$C_DIM" "$TEXT" "$C_OFF"
	fi
	loaded=1
	load_versions || loaded=0
	[ ! -t 1 ] || printf '\r\033[K'
	[ "$loaded" = 1 ] || fail "GitHub did not return the list of versions, try again later" "GitHub не вернул список версий, повторите позже"

	if [ "$LIST_ONLY" = 1 ]; then
		print_list
		exit 0
	fi
	if [ "$INTERACTIVE" = 1 ]; then run_menu; else pick_automatically; fi

	case "$URL" in
		"$DOWNLOADS"*) ;;
		*) fail "unexpected download address" "неожиданный адрес загрузки" ;;
	esac
	[ "${#DIGEST}" = 64 ] || fail "release checksum was not found" "контрольная сумма релиза не найдена"

	printf '\n  %s%sexDesktop %s%s  %s%s%s\n\n' "$C_BOLD" "$C_ACCENT" "$VERSION" "$C_OFF" "$C_DIM" "$PLATFORM_NAME" "$C_OFF"
	if is_downgrade; then
		step_warn "Older than the saved data, a new login will be required" "Старше сохранённых данных, потребуется повторный вход"
	fi
	if [ "$DRY_RUN" = 1 ]; then
		printf '  %s\n  %s\n  menu=%s tgws=%s ayu=%s launch=%s\n\n' "$URL" "$PREFIX" "$OPT_MENU" "$OPT_TGWS" "$OPT_AYU" "$OPT_LAUNCH"
		exit 0
	fi

	RUNNING=0
	if is_running; then RUNNING=1; fi
	download
	verify
	if [ "$OS" = "Linux" ]; then install_linux; else install_macos; fi
	[ "$OPT_TGWS" = 0 ] || install_tgws
	mkdir -p "$DATA_DIR"
	printf 'ayu=%s\ntgws=%s\n' "$OPT_AYU" "$OPT_TGWS" > "$DATA_DIR/exd_install.conf"
	printf '%s\n' "$VERSION" > "$DATA_DIR/exd_version"

	tr_ "exDesktop $VERSION is installed" "exDesktop $VERSION установлен"
	printf '\n  %s%s%s\n' "$C_BOLD" "$TEXT" "$C_OFF"
	short_path "$TARGET"
	tr_ "Folder: $SHORT" "Папка: $SHORT"
	printf '  %s%s%s\n' "$C_DIM" "$TEXT" "$C_OFF"
	if [ "$OS" = "Linux" ]; then
		case ":$PATH:" in
			*":$HOME/.local/bin:"*) RUN_COMMAND="exdesktop" ;;
			*) RUN_COMMAND="~/.local/bin/exdesktop" ;;
		esac
		tr_ "Command: $RUN_COMMAND" "Команда запуска: $RUN_COMMAND"
		printf '  %s%s%s\n' "$C_DIM" "$TEXT" "$C_OFF"
	fi
	if [ "$RUNNING" = 1 ]; then
		step_warn "Restart exDesktop to switch to this version" "Для перехода на эту версию требуется перезапуск exDesktop"
	elif [ "$OPT_LAUNCH" = 1 ]; then
		launch
	fi
	printf '\n'
}

main "$@"
