#!/usr/bin/env bash
# transcode.sh — перекодировать все видео в media/ в формат оптимальный для RPi Zero 2 W
# Выход: H.264 Baseline/Main, AAC, MP4, 720p max, 30fps max
#
# Использование:
#   ./transcode.sh                  # перекодировать всё в media/
#   ./transcode.sh --dry-run        # только показать команды, ничего не делать
#   ./transcode.sh --res 1080       # максимальное разрешение 1080p (дефолт: 720)
#   ./transcode.sh --crf 23         # качество (18=лучше, 28=хуже, дефолт: 23)

set -euo pipefail

# ── Конфигурация ──────────────────────────────────────────────────────────────
MEDIA_DIR="$(dirname "$0")/media"
OUTPUT_SUFFIX="_rpi"        # суффикс для перекодированных файлов
MAX_RES=720                 # максимальная высота в пикселях
MAX_FPS=30                  # максимальная частота кадров
CRF=23                      # качество: 18 (лучше) → 28 (хуже)
PRESET="fast"               # fast/medium/slow — скорость кодирования
AUDIO_BITRATE="128k"        # битрейт аудио
DRY_RUN=false               # только показать команды

# Поддерживаемые расширения
EXTENSIONS=("mp4" "mkv" "avi" "mov" "webm" "ts" "m4v" "MP4" "MKV" "AVI" "MOV")

# ── Цвета ─────────────────────────────────────────────────────────────────────
RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'
BLUE='\033[0;34m'; CYAN='\033[0;36m'; BOLD='\033[1m'; NC='\033[0m'

log_info()  { echo -e "${BLUE}[INFO]${NC}  $*"; }
log_ok()    { echo -e "${GREEN}[OK]${NC}    $*"; }
log_warn()  { echo -e "${YELLOW}[WARN]${NC}  $*"; }
log_error() { echo -e "${RED}[ERROR]${NC} $*"; }
log_step()  { echo -e "${CYAN}[>>]${NC}    $*"; }

# ── Парсинг аргументов ────────────────────────────────────────────────────────
while [[ $# -gt 0 ]]; do
    case "$1" in
        --dry-run)   DRY_RUN=true; shift ;;
        --res)       MAX_RES="$2"; shift 2 ;;
        --crf)       CRF="$2"; shift 2 ;;
        --preset)    PRESET="$2"; shift 2 ;;
        --dir)       MEDIA_DIR="$2"; shift 2 ;;
        -h|--help)
            echo "Использование: $0 [--dry-run] [--res 720] [--crf 23] [--preset fast] [--dir ./media]"
            exit 0 ;;
        *) log_error "Неизвестный аргумент: $1"; exit 1 ;;
    esac
done

# ── Проверки ──────────────────────────────────────────────────────────────────
if ! command -v ffmpeg &>/dev/null; then
    log_error "ffmpeg не найден. Установите: sudo apt install ffmpeg"
    exit 1
fi

if ! command -v ffprobe &>/dev/null; then
    log_error "ffprobe не найден. Установите: sudo apt install ffmpeg"
    exit 1
fi

if [[ ! -d "$MEDIA_DIR" ]]; then
    log_error "Папка media не найдена: $MEDIA_DIR"
    exit 1
fi

# ── Функция: проверить нужно ли перекодирование ───────────────────────────────
needs_transcode() {
    local file="$1"

    local vcodec acodec height fps_num fps_den fps profile level
    vcodec=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=codec_name -of csv=p=0 "$file" 2>/dev/null || echo "unknown")
    acodec=$(ffprobe -v error -select_streams a:0 \
        -show_entries stream=codec_name -of csv=p=0 "$file" 2>/dev/null || echo "none")
    height=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=height -of csv=p=0 "$file" 2>/dev/null || echo "0")
    fps_num=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=r_frame_rate -of csv=p=0 "$file" 2>/dev/null | cut -d'/' -f1 || echo "0")
    fps_den=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=r_frame_rate -of csv=p=0 "$file" 2>/dev/null | cut -d'/' -f2 || echo "1")
    profile=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=profile -of csv=p=0 "$file" 2>/dev/null || echo "")
    level=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=level -of csv=p=0 "$file" 2>/dev/null || echo "0")

    local fps=0
    [[ "$fps_den" -gt 0 ]] && fps=$((fps_num / fps_den))

    # Нужно перекодировать если:
    # - видео не h264
    [[ "$vcodec" != "h264" ]] && return 0
    # - аудио не aac и не pcm и не none
    [[ "$acodec" != "aac" && "$acodec" != "none" && "$acodec" != "" ]] && return 0
    # - высота больше MAX_RES
    [[ "$height" -gt "$MAX_RES" ]] && return 0
    # - fps > MAX_FPS
    [[ "$fps" -gt "$MAX_FPS" ]] && return 0
    # - профиль High (может не поддерживаться HW декодером RPi)
    [[ "$profile" == "High" && "$level" -gt 41 ]] && return 0

    return 1  # перекодировать не нужно
}

# ── Функция: получить инфо о файле ────────────────────────────────────────────
get_file_info() {
    local file="$1"
    local vcodec height fps_str duration size

    vcodec=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=codec_name -of csv=p=0 "$file" 2>/dev/null || echo "?")
    height=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=height -of csv=p=0 "$file" 2>/dev/null || echo "?")
    fps_str=$(ffprobe -v error -select_streams v:0 \
        -show_entries stream=r_frame_rate -of csv=p=0 "$file" 2>/dev/null || echo "?")
    duration=$(ffprobe -v error \
        -show_entries format=duration -of csv=p=0 "$file" 2>/dev/null | \
        awk '{printf "%dm%ds", $1/60, $1%60}' || echo "?")
    size=$(du -sh "$file" 2>/dev/null | cut -f1 || echo "?")

    echo "codec=${vcodec} height=${height} fps=${fps_str} duration=${duration} size=${size}"
}

# ── Основной цикл ─────────────────────────────────────────────────────────────
echo -e "${BOLD}╔══════════════════════════════════════════════╗${NC}"
echo -e "${BOLD}║  c_viewer — Transcoder for RPi Zero 2 W     ║${NC}"
echo -e "${BOLD}╚══════════════════════════════════════════════╝${NC}"
echo ""
log_info "Папка: $MEDIA_DIR"
log_info "Макс. разрешение: ${MAX_RES}p | Макс. FPS: ${MAX_FPS} | CRF: ${CRF} | Preset: ${PRESET}"
[[ "$DRY_RUN" == true ]] && log_warn "DRY-RUN режим: файлы не изменяются"
echo ""

# Собираем список файлов
declare -a ALL_FILES
for ext in "${EXTENSIONS[@]}"; do
    while IFS= read -r -d '' file; do
        # Пропустить уже перекодированные файлы (с суффиксом _rpi)
        basename="${file%.*}"
        [[ "$basename" == *"$OUTPUT_SUFFIX" ]] && continue
        ALL_FILES+=("$file")
    done < <(find "$MEDIA_DIR" -maxdepth 1 -name "*.${ext}" -print0 2>/dev/null)
done

if [[ ${#ALL_FILES[@]} -eq 0 ]]; then
    log_warn "Видеофайлы не найдены в $MEDIA_DIR"
    exit 0
fi

log_info "Найдено файлов: ${#ALL_FILES[@]}"
echo ""

# Счётчики
count_skip=0
count_transcode=0
count_error=0
count_done=0

for input_file in "${ALL_FILES[@]}"; do
    filename=$(basename "$input_file")
    name="${filename%.*}"
    ext="${filename##*.}"
    output_file="${MEDIA_DIR}/${name}${OUTPUT_SUFFIX}.mp4"

    echo -e "${BOLD}── $filename${NC}"
    info=$(get_file_info "$input_file")
    log_info "$info"

    # Пропустить если уже есть готовый файл
    if [[ -f "$output_file" ]]; then
        log_warn "Уже существует: $(basename "$output_file") — пропускаем"
        ((count_skip++)) || true
        echo ""
        continue
    fi

    # Проверить нужно ли перекодирование
    if ! needs_transcode "$input_file"; then
        log_ok "Уже оптимальный формат — копируем контейнер (без перекодирования)"
        cmd=(
            ffmpeg -v warning -stats
            -i "$input_file"
            -c:v copy
            -c:a copy
            -movflags +faststart
            "$output_file"
        )
    else
        log_step "Перекодирование → H.264 ${MAX_RES}p / ${MAX_FPS}fps / CRF=${CRF}"

        # Фильтр масштабирования: уменьшить если height > MAX_RES, сохранить AR
        # scale=-2:min(ih\,MAX_RES) — делает высоту не больше MAX_RES, ширину кратной 2
        # fps=fps=MAX_FPS — ограничить fps
        vf_scale="scale=-2:min(ih\\,${MAX_RES})"
        vf_fps="fps=fps=${MAX_FPS}"
        vf="${vf_scale},${vf_fps}"

        cmd=(
            ffmpeg -v warning -stats
            -i "$input_file"
            -c:v libx264
            -profile:v main          # Main profile — поддерживается HW декодером RPi
            -level:v 4.1             # Level 4.1 — поддерживает до 1080p@30
            -preset "$PRESET"
            -crf "$CRF"
            -vf "$vf"
            -c:a aac
            -b:a "$AUDIO_BITRATE"
            -ac 2                    # Стерео
            -movflags +faststart     # Метаданные в начало файла (быстрый старт)
            -map_metadata 0          # Сохранить метаданные
            -map 0:v:0               # Только первый видеопоток
            -map 0:a:0?              # Первый аудиопоток (если есть)
            "$output_file"
        )
    fi

    if [[ "$DRY_RUN" == true ]]; then
        log_warn "DRY-RUN: ${cmd[*]}"
        ((count_transcode++)) || true
    else
        if "${cmd[@]}"; then
            new_size=$(du -sh "$output_file" 2>/dev/null | cut -f1 || echo "?")
            log_ok "Готово → $(basename "$output_file") ($new_size)"
            ((count_done++)) || true
            ((count_transcode++)) || true
        else
            log_error "Ошибка при обработке: $filename"
            rm -f "$output_file"  # удалить битый файл
            ((count_error++)) || true
        fi
    fi
    echo ""
done

# ── Итог ──────────────────────────────────────────────────────────────────────
echo -e "${BOLD}══════════════════════════════${NC}"
echo -e "${BOLD}Итог:${NC}"
log_info "Обнаружено:         ${#ALL_FILES[@]}"
log_ok   "Перекодировано:     $count_done"
log_warn "Пропущено (уже ОК): $count_skip"
[[ $count_error -gt 0 ]] && log_error "Ошибок: $count_error"

if [[ "$DRY_RUN" == false && $count_done -gt 0 ]]; then
    echo ""
    log_info "Перекодированные файлы содержат суффикс '${OUTPUT_SUFFIX}'."
    log_info "Проверьте качество, затем можете удалить оригиналы:"
    echo -e "  ${CYAN}find $MEDIA_DIR -name '*${OUTPUT_SUFFIX}.mp4' -exec ls -lh {} \\;${NC}"
fi
